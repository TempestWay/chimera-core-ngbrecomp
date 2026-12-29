#!/usr/bin/env bash
set -euo pipefail
kit="$PWD/kit"
sr="$kit/build/cpp/guest-sysroot"
mkdir -p build/lifted
export sr
compile_unit() {
    gcc -O1 -fno-optimize-sibling-calls -w -fno-strict-aliasing -fwrapv -ffunction-sections -fdata-sections \
      -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large \
      -fcf-protection=none -fno-stack-protector -mstack-protector-guard=global \
      -fno-pic -fno-pie -Igenerated -Iupstream/src \
      -Iupstream/xboxrecomp/templates/runtime -Iupstream/xboxrecomp/include \
      -Iupstream/xboxrecomp/src -Iupstream/xboxrecomp/src/kernel \
      -c "$1" -o "build/lifted/$(basename "$1").o"
}
export -f compile_unit
printf '%s\0' generated/*.c | xargs -0 -n1 -P3 bash -c 'compile_unit "$1"' _
ld -r build/lifted/*.o -o build/lifted/game.obj
nm -u build/lifted/game.obj > build/lifted/imports.txt
cat build/lifted/imports.txt


