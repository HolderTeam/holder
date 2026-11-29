cmake_minimum_required(VERSION 3.22)

project(holder_kit LANGUAGES C CXX)

set(HOLDER_KIT_INSTALL_DIR "holderkit" CACHE STRING "Python package installation directory")
set(HOLDER_PYTHON_NATIVE_INSTALL_DIR "${HOLDER_KIT_INSTALL_DIR}")

# Source archives carry a copy of the native build alongside the Kit package.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../_build_support.py"
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../native/CMakeLists.txt")
  add_subdirectory(../native native)
else()
  add_subdirectory(native)
endif()

install(DIRECTORY src/holderkit/ DESTINATION "${HOLDER_KIT_INSTALL_DIR}"
  FILES_MATCHING PATTERN "*.py" PATTERN "py.typed")
