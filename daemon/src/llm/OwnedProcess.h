#pragma once

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace holder::llm {

// A program that Holder started for itself, and that ends with it, along with what it started.
class OwnedProcess {
 public:
  // Throws if it can't be started.
  OwnedProcess(
      const std::filesystem::path& program,
      std::vector<std::string> arguments,
      std::chrono::milliseconds patience = std::chrono::seconds(3)
  );
  // Asks it to end, which lets it end its own processes, and makes it once patience has run out.
  ~OwnedProcess();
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
