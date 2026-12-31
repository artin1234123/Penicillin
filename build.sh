#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Requires official MinGW-w64 x86_64 tools. Optional local toolchain:
if [[ -f toolchain/env.sh ]]; then source toolchain/env.sh; fi
mkdir -p build
x86_64-w64-mingw32-windres app.rc -O coff -o build/app.res
x86_64-w64-mingw32-g++ -std=c++17 -D_WIN32_WINNT=0x0A00 -O2 -Wall -Wextra -Wpedantic -Werror -municode -mwindows -static -static-libgcc -static-libstdc++ main.cpp build/app.res -o build/Penicillin.exe -lgdiplus -lcomdlg32 -lshell32 -lole32 -luuid -lgdi32 -luser32 -lcomctl32
x86_64-w64-mingw32-strip build/Penicillin.exe
for source in tests/*_tests.cpp; do
  name=$(basename "$source" .cpp)
  if [[ "$name" != *_windows_tests ]]; then
    g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror "$source" -o "build/$name"
    "build/$name"
  fi
  # Native Windows test executables are built here and must run on Windows.
  x86_64-w64-mingw32-g++ -std=c++17 -D_WIN32_WINNT=0x0A00 -O2 -Wall -Wextra -Wpedantic -Werror -static -static-libgcc -static-libstdc++ "$source" -o "build/$name.exe" -lgdiplus -lcomdlg32 -lshell32 -lole32 -luuid -lgdi32 -luser32 -lcomctl32
done
python3 tests/layout_tests.py
