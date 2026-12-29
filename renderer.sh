#!/usr/bin/env bash
set -euo pipefail
tp=upstream/xboxrecomp/third_party
xr=upstream/xboxrecomp/src
head -14 "$tp/fetch.sh" > "$tp/graphics.sh"
bash "$tp/graphics.sh"
sr="$PWD/kit/build/cpp/guest-sysroot"
cpp="$sr/include/c++/$(gcc -dumpfullversion)"
flags="-specs $sr/lib/musl-gcc.specs -fvisibility=hidden -mcmodel=large -fcf-protection=none -fno-stack-protector -fno-pic -fno-pie -O1 -DNDEBUG -fno-strict-aliasing -I$tp/Vulkan-Headers/include -I$tp/volk -I$tp/VulkanMemoryAllocator/include"
mkdir -p build/render
python3 renderer.py
gcc $flags -c "$tp/volk/volk.c" -o build/render/volk.o
export flags cpp xr sr; printf "%s\n" build/d3d/{hle,vk/{pack_loader,backend,backend_draw,backend_textures,backend_present,spirv},gpu/{vertex,texture,shaders}}.cpp "$xr/nv2a_vk/shim/util/vma.cc" | xargs -P 2 -n1 bash -ec 'src=$0
    g++ $flags -std=c++20 -I"$cpp" -I"$cpp/x86_64-linux-musl" -Ibuild -Ibuild/shaders/include -Iupstream/src -Ibuild/d3d -Ibuild/d3d/compat -I"$xr" -I"$xr/nv2a_vk/host" -DVK_NO_PROTOTYPES -DVMA_STATIC_VULKAN_FUNCTIONS=0 -DVMA_DYNAMIC_VULKAN_FUNCTIONS=0 -c "$src" -o "build/render/$(basename "$src").o"
'
ld -r build/render/*.o -o build/d3d.obj
nm -u build/d3d.obj | grep -E ' (ngb|nv2a|xbox|recomp|apu|vk|d3d)' || true

