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
