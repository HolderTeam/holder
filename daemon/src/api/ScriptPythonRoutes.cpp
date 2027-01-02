#include "api/ScriptPythonRoutes.h"

#include "api/generated/DaemonTypes.h"
#include "scripts/Scripts.h"

#include <utility>

namespace holder::api {
namespace {

ScriptPython describe(scripts::PythonState state) {
  return {
      std::move(state.version),
      state.download_bytes,
      std::move(state.status),
      state.received_bytes,
      std::move(state.error)
  };
}

ScriptPython none() { return {"", 0, "unsupported", 0, std::nullopt}; }

} // namespace

ScriptPython get_script_python(scripts::Scripts* scripts) {
  return scripts ? describe(scripts->python->state()) : none();
}

ScriptPython install_script_python(scripts::Scripts* scripts) {
  if (!scripts) throw scripts::PythonUnavailable("There is no Python for this computer.");
  return describe(scripts->python->install());
}

ScriptPython cancel_script_python_install(scripts::Scripts* scripts) {
  return scripts ? describe(scripts->python->cancel()) : none();
}

ScriptPython remove_script_python(scripts::Scripts* scripts) {
  return scripts ? describe(scripts->python->remove()) : none();
}

} // namespace holder::api
