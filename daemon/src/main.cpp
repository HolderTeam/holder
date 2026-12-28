#include "app/DaemonApp.h"
#include "app/Entrypoint.h"
#include "app/FatalError.h"

#include <spdlog/spdlog.h>

int main(int argc, char* argv[]) {
  const int result = holder::app::run_entrypoint(
      argc,
      argv,
      holder::app::run_daemon,
      holder::app::report_fatal_error
  );
  // Only now that everything in run_daemon is gone, as some of it logs while it closes.
  spdlog::shutdown();
  return result;
}
