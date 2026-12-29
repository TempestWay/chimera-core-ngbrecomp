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
