The Penicillin Windows x64 v1.6.0 binary is built with official llvm-mingw 20261020
(Clang 23.1.4), statically linking its C++ and compiler support runtimes.

LLVM-runtime.txt: Apache License 2.0 with LLVM exceptions, copied unchanged
from the verified official toolchain's LICENSE.TXT. This covers LLVM runtime
components, including libc++, libc++abi, libunwind, and compiler-rt.

MinGW-w64.txt: retained MinGW-w64 licensing notices. MinGW-w64 headers and
support libraries are used by both supported Windows build approaches.

GCC-runtime.txt: retained for users building the source with the supported
GCC/MinGW build.sh path. The supplied LLVM build does not use libstdc++ DLLs.

Toolchain source and release:
https://github.com/mstorsjo/llvm-mingw
https://github.com/mstorsjo/llvm-mingw/releases/tag/20261020

Official Windows x64 UCRT archive SHA-256 (verified before extraction):
fd5462b7f5d93b2ff981fcd3f9c7e427e47f3203c64ea91c27bcc444eebd74cd
