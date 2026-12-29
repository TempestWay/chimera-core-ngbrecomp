"""Use the pinned installer routines without desktop setup or filesystem writes."""
from pathlib import Path
src = Path('upstream/src/install.c').read_text()
def part(start, end):
    a = src.index(start)
    return src[a:src.index(end, a)]
Path('build/disc.h').write_text(
    part('#define NGB_XBE_SIZE', 'static char s_err') +
    part('/* The retail XBE', '    return ok ? 0 : 1;') + '    return ok ? 0 : 1;\n}\n' +
    part('static int ascii_strcasecmp', '#if !defined(_WIN32)') +
    part('/* ---- XDVDFS', 'static int copy_out'))

kernel=Path('upstream/xboxrecomp/src/kernel')
layout=(kernel/'xbox_memory_layout.h').read_text()
src=(kernel/'kernel_bridge.c').read_text()
Path('build/exports.h').write_text(
    '\n'.join(line for line in layout.splitlines()
              if line.startswith(('#define KDATA_', '#define XBOX_KERNEL_DATA_BASE ')))+
    '\n'+part('static uint32_t kernel_data_va_for_ordinal', '/**\n * Initialize kernel data export').replace('ULONG ordinal','uint32_t ordinal')+
    part('static void kernel_data_init(void)', '    /* KeTickCount (ordinal 156)').replace('BRIDGE_MEM','MEM')+'}\n')

status=part('static void bridge_RtlNtStatusToDosError(void)', '\n}')
Path('build/status.h').write_text(status.replace('STACK_ARG(0)','arg(0)')+'\n    g_esp+=8;\n}\n')
src=(kernel/'kernel_path.c').read_text()
src=src[src.index('static void xbox_write_partition_table_posix'):]
Path('build/disk.h').write_text(
    'static void partition_table(uint8_t *sector) {\n'+
    part('    static const struct { const char *name;', '    unsigned char sector[512];')+
    '    size_t i;\n'+part('    memset(sector,','    if (pwrite(').replace('sizeof(sector)','512')+'}\n')

audio=Path('upstream/src/audio')
src=(audio/'dsound_hle.cpp').read_text()
src=src.replace('#include <SDL.h>','').replace('#include "nv2a_vk/host/threadload.h"','')
src=src.replace('recomp_load_sample(RECOMP_LOAD_AUDIO);','')
src=src[:src.index('void SdlCallback')]+"""
void Start() {g_started=true;g_surround=false;}
extern "C" void ngb_mix(int16_t *samples) {
    float pcm[1600]={};
    if (g_started) Pull(pcm,800);
    for (int i=0;i<1600;i++) samples[i]=(int16_t)(32767*std::clamp(pcm[i],-1.f,1.f));
}
"""+src[src.index('void ReadFormat('):]
Path('build/mixer.cpp').write_text(src)
src=(audio/'dsound.c').read_text().split('void mcpx_apu_set_hrtf')[0]
Path('build/sound.c').write_text(src.replace('#include "platform/vcpu.h"','#define XBOX_HAS_VCPU 0'))
Path('build/kernel').mkdir(exist_ok=True)
src=Path('upstream/src/d3d/compat/kernel/kernel.h').read_text()
src=src.replace('extern "C" ptrdiff_t g_xbox_mem_offset;', 'extern "C" uintptr_t ngb_address(uint32_t);')
Path('build/kernel/kernel.h').write_text(src.replace('uintptr_t(va) + uintptr_t(g_xbox_mem_offset)','ngb_address(va)'))
# Use the portable integrity routines from the pinned Xbox kernel.
src=(kernel/'kernel.h').read_text()
types=src[src.index('typedef struct _XBOX_SHA_CONTEXT'):src.index('*PXBOX_RC4_CONTEXT;')+len('*PXBOX_RC4_CONTEXT;')]
src=(kernel/'kernel_crypto.c').read_text()
impl=src[src.index('static ULONG sha1_rotate_left'):src.index('\n}',src.index('VOID __stdcall xbox_XcHMAC'))+2]
Path('build/integrity.h').write_text('typedef unsigned char UCHAR; typedef uint32_t ULONG;\n#define SecureZeroMemory(p,n) explicit_bzero(p,n)\n'+types+'\n'+impl.replace('VOID __stdcall','static void'))
