#include "api/ScriptPythonRoutes.h"

#include "api/generated/DaemonTypes.h"
#include "scripts/PythonInstall.h"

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

ScriptPython get_script_python(scripts::PythonInstall* python) {
  return python ? describe(python->state()) : none();
}

ScriptPython install_script_python(scripts::PythonInstall* python) {
  if (!python) throw scripts::PythonUnavailable("There is no Python for this computer.");
  return describe(python->install());
}

ScriptPython cancel_script_python_install(scripts::PythonInstall* python) {
  return python ? describe(python->cancel()) : none();
}

ScriptPython remove_script_python(scripts::PythonInstall* python) {
  return python ? describe(python->remove()) : none();
}

} // namespace holder::api
