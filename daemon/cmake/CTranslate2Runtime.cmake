option(HOLDER_BUILD_CTRANSLATE2_MPS "Build the local CTranslate2 runtime with experimental Metal support" OFF)
if(HOLDER_BUILD_CTRANSLATE2_MPS AND NOT APPLE)
  message(FATAL_ERROR "HOLDER_BUILD_CTRANSLATE2_MPS requires macOS")
endif()
set(holder_ctranslate2_version 4.9.1)
if(NOT HOLDER_BUILD_CTRANSLATE2_MPS)
  find_package(ctranslate2 ${holder_ctranslate2_version} EXACT CONFIG QUIET)
  if(ctranslate2_FOUND)
    return()
  endif()
endif()

if(WIN32)
  message(FATAL_ERROR "CTranslate2 ${holder_ctranslate2_version} is required. Use the daemon's Windows vcpkg preset.")
endif()

set(packaging "${CMAKE_CURRENT_SOURCE_DIR}/packaging")
set(prepare_script "${packaging}/prepare-ctranslate2-source.sh")
set(build_script "${packaging}/build-ctranslate2.sh")
set(export_map "${CMAKE_CURRENT_LIST_DIR}/ctranslate2-elf.map")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${prepare_script}" "${build_script}" "${export_map}")
file(SHA256 "${prepare_script}" prepare_hash)
file(SHA256 "${build_script}" build_hash)
file(SHA256 "${export_map}" export_hash)

# Keep the runtime separate from Holder's compiler flags and bundled C++ libraries.
# Reuse the completed install when reconfiguring with the same compiler and SDK.
set(runtime_args)
if(HOLDER_BUILD_CTRANSLATE2_MPS)
  list(APPEND runtime_args "-DWITH_MPS=ON")
endif()
foreach(setting IN ITEMS CMAKE_CXX_COMPILER CMAKE_CXX_COMPILER_TARGET
    CMAKE_TOOLCHAIN_FILE CMAKE_SYSROOT CMAKE_OSX_ARCHITECTURES
    CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT)
  if(NOT "${${setting}}" STREQUAL "")
    string(REPLACE ";" "\\;" value "${${setting}}")
    list(APPEND runtime_args "-D${setting}=${value}")
  endif()
endforeach()
string(SHA256 runtime_key
  "${prepare_hash};${build_hash};${export_hash};${CMAKE_CXX_COMPILER_VERSION};${runtime_args}")
string(SUBSTRING "${runtime_key}" 0 16 runtime_key)
set(runtime_dir "${CMAKE_CURRENT_BINARY_DIR}/ctranslate2/${runtime_key}")
set(HOLDER_BUILT_CTRANSLATE2_PREFIX "${runtime_dir}/install")
set(runtime_config "${HOLDER_BUILT_CTRANSLATE2_PREFIX}/lib/cmake/ctranslate2")

if(NOT EXISTS "${runtime_dir}/installed" OR
    NOT EXISTS "${runtime_config}/ctranslate2Config.cmake" OR
    NOT EXISTS "${HOLDER_BUILT_CTRANSLATE2_PREFIX}/lib/${CMAKE_SHARED_LIBRARY_PREFIX}ctranslate2${CMAKE_SHARED_LIBRARY_SUFFIX}")
  find_program(holder_bash bash REQUIRED)
  message(STATUS "Building pinned CTranslate2 ${holder_ctranslate2_version}")
  execute_process(COMMAND "${holder_bash}" "${prepare_script}" "${runtime_dir}/source"
    COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "HOLDER_CMAKE_COMMAND=${CMAKE_COMMAND}"
    "${holder_bash}" "${build_script}" "${runtime_dir}/source" "${runtime_dir}/build"
    "${HOLDER_BUILT_CTRANSLATE2_PREFIX}" ${runtime_args}
    COMMAND_ERROR_IS_FATAL ANY)
  file(TOUCH "${runtime_dir}/installed")
endif()

set(ctranslate2_DIR "${runtime_config}")
find_package(ctranslate2 ${holder_ctranslate2_version} EXACT CONFIG REQUIRED NO_DEFAULT_PATH)
unset(ctranslate2_DIR CACHE)
