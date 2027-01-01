#include "home/DeviceInvitations.h"

#include "api/support/Time.h"
#include "git/GitOps.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "home/AddDevice.h"
#include "home/ShareHome.h"
#include "identity/Uuid.h"
#include "platform/Db.h"

#include <sodium.h>
#include <spdlog/spdlog.h>

#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <stop_token>
#include <thread>
#include <utility>

namespace holder::home {
namespace {

bool is_over(InvitationStatus status) {
  switch (status) {
  case InvitationStatus::Starting:
  case InvitationStatus::WaitingForDevice:
  case InvitationStatus::WaitingForNumber:
  case InvitationStatus::Sending:
    return false;
  default:
    return true;
  }
}

std::string for_the_person(const std::exception& error) {
  std::string message = error.what();
  if (message.starts_with("conflict: ")) message.erase(0, 10);
  return message;
}

} // namespace

bool adding_devices_is_on() {
  const auto* on = std::getenv("HOLDER_UNREVIEWED_ADD_DEVICE");
  return on && std::string_view(on) == "1";
}

class DeviceInvitations::Attempt {
 public:
  explicit Attempt(const DeviceInvitationOptions& options)
      : options_(options) {
    progress_.id = identity::uuid_v4();
    worker_ = std::jthread([this](const std::stop_token& stop) {
      try {
        run(stop);
      } catch (const std::exception& error) {
        spdlog::warn("Couldn't add a device to Home: {}", error.what());
        end(InvitationStatus::Failed, for_the_person(error));
      }
      finished_ = true;
    });
  }

  InvitationProgress progress() const {
    const std::lock_guard lock(mutex_);
    return progress_;
  }

  bool finished() const { return finished_; }

  bool type_number(const std::string& number) {
    {
      const std::lock_guard lock(mutex_);
      if (progress_.status != InvitationStatus::WaitingForNumber) return false;
      progress_.status = InvitationStatus::Sending;
      progress_.wrong_number = false;
      typed_ = number;
    }
    changed_.notify_all();
    return true;
  }

  void cancel() {
    {
      const std::lock_guard lock(mutex_);
      if (is_over(progress_.status)) return;
      if (progress_.status != InvitationStatus::Sending)
        end_locked(InvitationStatus::Cancelled, {});
    }
    worker_.request_stop();
  }

  void close() {
    closing_ = true;
    worker_.request_stop();
  }

 private:
  void run(const std::stop_token& stop) {
    holder::platform::Db db;
    db.open(options_.db_path, holder::platform::DbOpen::ExistingOnly);
    holder::git::RealGitOps git;
    holder::git::RemoteAccess access;
    access.credentials = options_.credentials
                             ? options_.credentials()
                             : std::make_shared<holder::git::SshAgentAndFileCredentialProvider>();
    git.set_credential_provider(access.credentials); // Home syncs before its key is sent.
    const auto expires_at = options_.now() + kCodeLastsSeconds;
    HomeInvitation invitation(
        db,
        git,
        std::move(access),
        options_.folder / progress().id.substr(0, 8), // Short, for Windows' limit on paths.
        expires_at - kCodeLastsSeconds
    );
    {
      const std::lock_guard lock(mutex_);
      if (progress_.status == InvitationStatus::Starting) {
        progress_.status = InvitationStatus::WaitingForDevice;
        progress_.code = invitation.code();
        progress_.home = invitation.home();
        progress_.expires_at = expires_at;
      }
    }
    follow(invitation, stop);
    if (closing_) return;
    try {
      invitation.cancel();
    } catch (const std::exception& error) {
      spdlog::info("Can't clear the messages for adding a device yet: {}", error.what());
    }
  }

  void follow(HomeInvitation& invitation, const std::stop_token& stop) {
    std::string not_checked; // Why the number wasn't, so that the person can type it again.
    while (!stop.stop_requested()) {
      if (auto number = take_number()) {
        try {
          const auto result = invitation.confirm(*number, options_.now());
          if (result == DeviceInvitation::Typed::Wrong) number_was_wrong();
          if (result == DeviceInvitation::Typed::Ended) return end_with(invitation.reason());
          not_checked.clear();
        } catch (const std::exception& error) {
          not_checked = for_the_person(error);
        }
      }
      try {
        switch (invitation.check(options_.now())) {
        case HomeInvitation::Step::WaitingForDevice:
          trouble({});
          break;
        case HomeInvitation::Step::WaitingForNumber:
          waiting_for_number(invitation.device_name(), not_checked);
          break;
        case HomeInvitation::Step::Sent:
          return end(InvitationStatus::Sent, {});
        case HomeInvitation::Step::Ended:
          return end_with(invitation.reason());
        }
      } catch (const std::exception& error) {
        spdlog::info("Can't look for a device to add yet: {}", error.what());
        trouble(for_the_person(error)); // The code is still good, so this only delays it.
      }
      std::unique_lock lock(mutex_);
      changed_.wait_for(lock, stop, options_.check_every, [&] {
        return typed_.has_value();
      });
    }
    end(InvitationStatus::Cancelled,
        invitation.is_sending()
            ? "This was stopped while your phone was being added, so it may have been added."
            : "");
  }

  void end_with(DeviceInvitation::Reason reason) {
    using Reason = DeviceInvitation::Reason;
    switch (reason) {
    case Reason::TooLate:
      return end(InvitationStatus::Expired, {});
    case Reason::WrongNumbers:
      return end(InvitationStatus::WrongNumbers, {});
    case Reason::TwoDevices:
      return end(InvitationStatus::TwoDevices, {});
    case Reason::ClockChanged:
      return end(InvitationStatus::Failed, "this computer's clock was put back, so the code ended");
    case Reason::Sent:
    case Reason::Closed: // LCOV_EXCL_LINE - neither ends an attempt that is followed.
      break;
    }
    end(InvitationStatus::Cancelled, {}); // LCOV_EXCL_LINE
  }

  std::optional<std::string> take_number() {
    const std::lock_guard lock(mutex_);
    return std::exchange(typed_, std::nullopt);
  }

  void number_was_wrong() {
    const std::lock_guard lock(mutex_);
    if (is_over(progress_.status)) return;
    progress_.status = InvitationStatus::WaitingForNumber;
    progress_.wrong_number = true;
  }

  void waiting_for_number(const std::string& device_name, const std::string& message) {
    const std::lock_guard lock(mutex_);
    if (is_over(progress_.status)) return;
    progress_.message = message;
    progress_.device_name = device_name;
    // A number typed meanwhile is still to be checked.
    if (!typed_) progress_.status = InvitationStatus::WaitingForNumber;
  }

  void trouble(const std::string& message) {
    const std::lock_guard lock(mutex_);
    if (!is_over(progress_.status)) progress_.message = message;
  }

  void end(InvitationStatus status, const std::string& message) {
    const std::lock_guard lock(mutex_);
    if (!is_over(progress_.status)) end_locked(status, message);
  }
  void end_locked(InvitationStatus status, const std::string& message) {
    progress_.status = status;
    sodium_memzero(progress_.code.data(), progress_.code.size());
    progress_.code.clear();
    progress_.message = message;
  }

  const DeviceInvitationOptions& options_;
  mutable std::mutex mutex_;
  std::condition_variable_any changed_;
  InvitationProgress progress_;
  std::optional<std::string> typed_;
  std::atomic<bool> closing_ = false;
  std::atomic<bool> finished_ = false;
  std::jthread worker_; // last, so it stops before what it uses is gone
};

DeviceInvitations::DeviceInvitations(DeviceInvitationOptions options)
    : options_(std::move(options)) {
  if (!options_.now) options_.now = api::support::now_epoch_seconds;
}

DeviceInvitations::~DeviceInvitations() {
  for (const auto& attempt : attempts_)
    attempt->close();
}

InvitationProgress DeviceInvitations::start() {
  const std::lock_guard lock(mutex_);
  if (!attempts_.empty())
    if (auto latest = attempts_.back()->progress(); !is_over(latest.status)) return latest;
  std::erase_if(attempts_, [](const auto& attempt) {
    return attempt->finished();
  });
  attempts_.push_back(std::make_shared<Attempt>(options_));
  return attempts_.back()->progress();
}

std::optional<InvitationProgress> DeviceInvitations::progress(std::string_view id) const {
  const std::lock_guard lock(mutex_);
  if (attempts_.empty()) return std::nullopt;
  auto latest = attempts_.back()->progress();
  if (latest.id != id) return std::nullopt;
  return latest;
}

bool DeviceInvitations::type_number(std::string_view id, const std::string& number) {
  const std::lock_guard lock(mutex_);
  return !attempts_.empty() && attempts_.back()->progress().id == id &&
         attempts_.back()->type_number(number);
}

void DeviceInvitations::cancel(std::string_view id) {
  const std::lock_guard lock(mutex_);
  if (!attempts_.empty() && attempts_.back()->progress().id == id) attempts_.back()->cancel();
}

} // namespace holder::home
