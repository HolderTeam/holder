#include "api/HomeInvitations.h"

#include "api/generated/DaemonTypes.h"
#include "home/DeviceInvitations.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace holder::api {
namespace {

using home::DeviceInvitations;
using home::InvitationStatus;

DeviceInvitations& turned_on(DeviceInvitations* invitations) {
  if (!invitations)
    throw HomeInvitationsUnavailable(
        "add_device_unavailable",
        "Adding a device isn't ready to use yet."
    );
  return *invitations;
}

const char* name_of(InvitationStatus status) {
  switch (status) {
  case InvitationStatus::Starting:
    return "starting";
  case InvitationStatus::WaitingForDevice:
    return "waiting_for_device";
  case InvitationStatus::WaitingForNumber:
    return "waiting_for_number";
  case InvitationStatus::Sending:
    return "sending";
  case InvitationStatus::Sent:
    return "sent";
  case InvitationStatus::Cancelled:
    return "cancelled";
  case InvitationStatus::Expired:
    return "expired";
  case InvitationStatus::WrongNumbers:
    return "wrong_numbers";
  case InvitationStatus::TwoDevices:
    return "two_devices";
  case InvitationStatus::Failed:
    break;
  }
  return "failed";
}

std::optional<std::string> unless_empty(std::string text) {
  if (text.empty()) return std::nullopt;
  return text;
}

std::optional<HomeToJoin> result(std::optional<home::HomeToCompare> home) {
  if (!home) return std::nullopt;
  return HomeToJoin{
      std::move(home->address),
      std::move(home->server),
      std::move(home->account),
      std::move(home->computer),
      std::move(home->home_code),
  };
}

HomeInvitation result(home::InvitationProgress progress) {
  return {
      std::move(progress.id),
      name_of(progress.status),
      unless_empty(std::move(progress.code)),
      result(std::move(progress.home)),
      unless_empty(std::move(progress.device_name)),
      progress.wrong_number,
      progress.expires_at,
      unless_empty(std::move(progress.message)),
  };
}

HomeInvitation latest(DeviceInvitations& invitations, const std::string& id) {
  auto progress = invitations.progress(id);
  if (!progress) throw HomeInvitationNotFound("not_found", "That isn't the latest attempt.");
  return result(std::move(*progress));
}

} // namespace

HomeInvitation start_home_invitation(DeviceInvitations* invitations) {
  return result(turned_on(invitations).start());
}

HomeInvitation get_home_invitation(DeviceInvitations* invitations, std::string invitation_id) {
  return latest(turned_on(invitations), invitation_id);
}

HomeInvitation type_home_invitation_number(
    DeviceInvitations* invitations,
    std::string invitation_id,
    HomeInvitationNumber request
) {
  auto& on = turned_on(invitations);
  if (request.number.size() != 6 ||
      request.number.find_first_not_of("0123456789") != std::string::npos)
    throw std::invalid_argument("The number has six digits.");
  (void)latest(on, invitation_id);
  if (!on.type_number(invitation_id, request.number))
    throw HomeInvitationConflict("not_waiting", "It isn't waiting for a number.");
  return latest(on, invitation_id);
}

HomeInvitation cancel_home_invitation(DeviceInvitations* invitations, std::string invitation_id) {
  auto& on = turned_on(invitations);
  on.cancel(invitation_id);
  return latest(on, invitation_id);
}

} // namespace holder::api
