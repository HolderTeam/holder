#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace holder::llm {

// What a program gets besides its arguments, and what is heard of it.
struct ProcessSetup {
  // Gets everything it prints. Without one, that goes where Holder's own output goes.
  std::filesystem::path output;
  // It is made to end, without being asked, soon after it has printed more bytes. 0 is no limit.
  std::uintmax_t most_output = 0;
  std::filesystem::path folder;
  // Added to Holder's own.
  std::vector<std::pair<std::string, std::string>> environment;
  // Called once it has ended, by itself or not, from a thread that mustn't destroy it.
  std::function<void(int exit_code)> ended;
};

// A program that Holder started for itself, and that ends with it, along with what it started.
class OwnedProcess {
 public:
  // Throws if it can't be started.
  OwnedProcess(
      const std::filesystem::path& program,
      std::vector<std::string> arguments,
      std::chrono::milliseconds patience = std::chrono::seconds(3),
      ProcessSetup setup = {}
  );
  // Asks it to end, which lets it end its own processes, and makes it once patience has run out.
  ~OwnedProcess();
  // Asks it to end, like the destructor, but without waiting for it.
  void end();
  OwnedProcess(const OwnedProcess&) = delete;
  OwnedProcess& operator=(const OwnedProcess&) = delete;

 private:
  std::mutex mu_;
  std::condition_variable changed_;
  bool end_ = false;
  // Lives as long as the program: Linux ends the program when the thread that started it ends.
  std::thread owner_;
};

} // namespace holder::llm
