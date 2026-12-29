set -euo pipefail
mkdir -p build
cp /usr/include/xxhash.h build/
python3 prepare.py
python3 kit/source/vk/gen-vk-bridge.py kit/extern/vulkan-headers/registry/vk.xml kit/source/vk/vk-entry-points.txt build
python3 stops.py
sed 's@recomp/gen/recomp_types.h@recomp_types.h@' upstream/src/fibers.c > build/fibers.c
gcc -O2 vm_test.c -o build/vm_test
build/vm_test
kit="$PWD/kit"
mb="$kit/build/cpp"
sr="$mb/guest-sysroot"
gcc -O2 -fno-optimize-sibling-calls -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large \
  -fcf-protection=none -fno-stack-protector -mstack-protector-guard=global \
  -fno-pic -fno-pie -DCHIMERA_GUEST -I"$kit/extern/emulibc" \
  -I"$kit/source/guest/include" -I"$kit/extern/jsmn" -Ibuild -Iupstream/src \
  -Ikit/source/vk -Ikit/extern/vulkan-headers/include -Iupstream/src/d3d -Igenerated kit/source/vk/vk-guest.c build/vk-bridge-guest.c graphics.c build/fibers.c upstream/src/fiber_delete.c upstream/src/d3d/{d3d_orig,d3d_hooks,gpu_regs}.c guest.c boot.c build/stops.c build/lifted/game.obj -lm -static -no-pie -Wl,--eh-frame-hdr,-O2,--no-relax,-z,stack-size=8388608 \
  -T "$kit/source/guest/linkscript.T" "$mb/source/guest/emulibc.c.o" \
  -o build/core.wbx
python3 package.py





