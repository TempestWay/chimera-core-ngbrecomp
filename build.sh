set -euo pipefail
mkdir -p build
cp /usr/include/xxhash.h build/
python3 prepare.py
test -f build/d3d.obj || bash renderer.sh
python3 kit/source/vk/gen-vk-bridge.py kit/extern/vulkan-headers/registry/vk.xml kit/source/vk/vk-entry-points.txt build
python3 stops.py
sed 's@recomp/gen/recomp_types.h@recomp_types.h@' upstream/src/fibers.c > build/fibers.c
sed -i '/^    sp = (uint64_t \*)((char \*)f->stack + HOST_FIBER_STACK);/i\    for (size_t k=0;k<HOST_FIBER_STACK;k+=4096) ((volatile char*)f->stack)[k]=0;' build/fibers.c
gcc -O2 saves_test.c -o build/saves_test
build/saves_test
gcc -O2 vm_test.c -o build/vm_test
build/vm_test
kit="$PWD/kit"
mb="$kit/build/cpp"
sr="$mb/guest-sysroot"
cpp="$sr/include/c++/$(gcc -dumpfullversion)"
g++ -std=c++20 -O2 -fno-strict-aliasing -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large -fcf-protection=none -fno-stack-protector -fno-pic -fno-pie -I"$cpp" -I"$cpp/x86_64-linux-musl" -Ibuild -Iupstream/src/audio -c build/mixer.cpp -o build/mixer.o
gcc -O2 -fno-optimize-sibling-calls -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large \
  -fcf-protection=none -fno-stack-protector -mstack-protector-guard=global \
  -fno-pic -fno-pie -DCHIMERA_GUEST -I"$kit/extern/emulibc" \
  -I"$kit/source/guest/include" -I"$kit/extern/jsmn" -Ibuild -Iupstream/src \
  -Ikit/source/vk -Ikit/extern/vulkan-headers/include -Iupstream/src/d3d -Igenerated kit/source/vk/vk-guest.c build/vk-bridge-guest.c graphics.c upstream/src/bc7.c build/fibers.c upstream/src/fiber_delete.c upstream/src/d3d/{d3d_orig,d3d_hooks,gpu_regs}.c -Iupstream/src/audio build/sound.c upstream/src/audio/dsound_{orig,hooks}.c build/mixer.o guest.c boot.c stock.c build/stops.c build/lifted/game.obj build/d3d.obj -Wl,--start-group build/shaders/lib/*.a -Wl,--end-group -lm -static -no-pie -Wl,--eh-frame-hdr,-O2,--no-relax,-z,stack-size=8388608 \
  -T "$kit/source/guest/linkscript.T" "$mb/source/guest/"{cxxglue,emulibc}.c.o -L"$sr/lib" -Wl,-u,pthread_once,-u,pthread_cond_wait,-u,pthread_cond_broadcast,-u,pthread_key_create -lstdc++ -lgcc -lgcc_eh -lc \
  -o build/core.wbx
python3 package.py
