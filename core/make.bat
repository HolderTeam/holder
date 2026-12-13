@echo off
setlocal
pushd "%~dp0" || exit /b 1

cmake --preset windows-vcpkg-debug && ^
cmake --build out/build/windows-vcpkg-debug --parallel && ^
ctest --test-dir out/build/windows-vcpkg-debug --output-on-failure --no-tests=error

set "result=%errorlevel%"
popd
exit /b %result%
