#!/usr/bin/env bash
set -euo pipefail
sr="$PWD/kit/build/cpp/guest-sysroot"
cpp="$sr/include/c++/$(gcc -dumpfullversion)"
flags="-specs $sr/lib/musl-gcc.specs -fvisibility=hidden -mcmodel=large -fcf-protection=none -fno-stack-protector -fno-pic -fno-pie -ffunction-sections -fdata-sections"
git clone -q -b 16.0.0 --depth 1 https://github.com/KhronosGroup/glslang.git build/glslang
cmake -S build/glslang -B build/compiler -G Ninja \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_INSTALL_PREFIX="$PWD/build/shaders" \
  -DCMAKE_C_FLAGS="$flags" -DCMAKE_CXX_FLAGS="$flags -I$cpp -I$cpp/x86_64-linux-musl" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O1 -DNDEBUG" \
  -DGLSLANG_TESTS=OFF -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_HLSL=ON -DENABLE_OPT=OFF \
  -DBUILD_EXTERNAL=OFF -DBUILD_SHARED_LIBS=OFF -DGLSLANG_ENABLE_INSTALL=ON
cmake --build build/compiler --parallel 3 --target install
cp build/glslang/LICENSE.txt build/shaders/LICENSE.txt
