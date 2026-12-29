"""Report every missing hand-written override at its original Xbox address."""
from pathlib import Path
import re
decls=Path('generated/recomp_funcs.h').read_text().split('/* Hand-written overrides')[1]
decls=decls.split('/* Unresolved call targets')[0]
with open('build/stops.c','w') as out:
    print('#include "recomp_funcs.h"',file=out)
    print('_Noreturn void halt_at(const char *, uint32_t);',file=out)
    for name,address in re.findall(r'void (\w+)\(void\);  /\* (0x\w+) \*/',decls):
        print(f'void {name}(void) {{ halt_at("Override", {address}); }}',file=out)

