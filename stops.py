"""Report every missing hand-written override at its original Xbox address."""
from pathlib import Path
import re
decls=Path('generated/recomp_funcs.h').read_text().split('/* Hand-written overrides')[1]
decls=decls.split('/* Unresolved call targets')[0]
linked={'sub_0032A280','sub_0032A293'}
linked.update(re.findall(r'^void (sub_\w+)\(void\)',Path('stock.c').read_text(),re.M))
for unit in ['d3d_hooks.c','gpu_regs.c','d3d_orig.c']:
    linked.update(re.findall(r'^void (sub_\w+)\(void\)',Path('upstream/src/d3d',unit).read_text(),re.M))
for unit in ['dsound_hooks.c','dsound_orig.c']:
    linked.update(re.findall(r'^void (sub_\w+)\(void\)',Path('upstream/src/audio',unit).read_text(),re.M))
with open('build/stops.c','w') as out:
    print('#include "recomp_funcs.h"',file=out)
    print('_Noreturn void halt_at(const char *, uint32_t);',file=out)
    for name,address in re.findall(r'void (\w+)\(void\);  /\* (0x\w+) \*/',decls):
        if name in linked: continue
        print(f'void {name}(void) {{ halt_at("Override", {address}); }}',file=out)






