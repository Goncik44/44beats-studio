#!/usr/bin/env bash
# Builds the tests and runs them. Used from Git Bash.
set -e
cd "$(dirname "$0")"
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --build build --config Release --target Tests -- -m -nologo -v:quiet
./build/Tests_artefacts/Release/Tests.exe
