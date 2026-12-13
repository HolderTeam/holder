@echo off
setlocal

if not defined VCPKG_ROOT if defined VCINSTALLDIR set "VCPKG_ROOT=%VCINSTALLDIR%vcpkg"

pushd "%~dp0" || exit /b 1

cmake --preset windows-vcpkg-tests-debug && ^
cmake --build --preset windows-vcpkg-tests-debug --parallel && ^
ctest --preset windows-vcpkg-tests-debug --no-tests=error

set "result=%errorlevel%"
popd
exit /b %result%
