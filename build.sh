set -euo pipefail
mkdir -p build
cp /usr/include/xxhash.h build/
python3 prepare.py
python3 stops.py
gcc -O2 vm_test.c -o build/vm_test
build/vm_test
kit="$PWD/kit"
mb="$kit/build/cpp"
sr="$mb/guest-sysroot"
gcc -O2 -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large \
  -fcf-protection=none -fno-stack-protector -mstack-protector-guard=global \
  -fno-pic -fno-pie -DCHIMERA_GUEST -I"$kit/extern/emulibc" \
  -I"$kit/source/guest/include" -I"$kit/extern/jsmn" -Ibuild -Iupstream/src \
  -Igenerated guest.c boot.c build/stops.c build/lifted/game.obj -lm -static -no-pie -Wl,--eh-frame-hdr,-O2,--no-relax,-z,stack-size=8388608 \
  -T "$kit/source/guest/linkscript.T" "$mb/source/guest/emulibc.c.o" \
  -o build/core.wbx
python3 package.py


