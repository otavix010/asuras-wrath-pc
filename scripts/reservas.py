"""The translated code's atomic sections locked by the address they update, not by the runtime's global lock (see
src/port/guest_lock.h): the same as scripts/reservas.ps1, for the Linux generator (scripts/linux/gerar.sh), whose
build runs it right after the code generation (port.cmake). In each generated file, a section's
REX_ENTER_GLOBAL_LOCK() moves below its lwarx/ldarx's address and becomes REX_ENTER_RESERVATION(ea):

    REX_ENTER_GLOBAL_LOCK();         // lwarx r9,0,r10
    // lwarx r9,0,r10           ->   ea = ctx.r10.u32;
    ea = ctx.r10.u32;                REX_ENTER_RESERVATION(ea);

and each stwcx./stdcx.'s compare-and-swap becomes StoreConditional, which fails if the section lost its lock to a fault.
A section of another shape keeps the global lock. A file is written only when it changes. Standard library only
(python3 -I; SteamOS's Python takes no packages).

    python3 -I scripts/reservas.py <generated/default>"""
import re
import sys
from pathlib import Path

PADRAO = re.compile(r'^([ \t]*)REX_ENTER_GLOBAL_LOCK\(\);(\r?\n)([ \t]*// l[wd]arx [^\r\n]*\r?\n)([ \t]*ea = [^\r\n;]*;\r?\n)',
                    re.MULTILINE)
TROCA = re.compile(r'reinterpret_cast<std::atomic<uint(32|64)_t>\*>\(REX_RAW_ADDR\(ea\)\)->compare_exchange_strong\('
                   r'ctx\.reserved\.u\1, (__builtin_bswap\1\([^\r\n;]*?\)), '
                   r'std::memory_order_acq_rel, std::memory_order_acquire\);')


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    feitas = restam = trocas = 0
    for f in sorted(Path(sys.argv[1]).glob('*.cpp')):
        # bytes in and out as they are (newlines included), the text read as UTF-8 like the PowerShell version
        texto = f.read_bytes().decode('utf-8')
        if 'REX_ENTER_GLOBAL_LOCK();' not in texto and 'compare_exchange_strong(' not in texto:
            continue
        novo, n = PADRAO.subn(lambda m: m.group(3) + m.group(4) + m.group(1) + 'REX_ENTER_RESERVATION(ea);' + m.group(2),
                              texto)
        novo, m = TROCA.subn(r'::port::guest_lock::StoreConditional(REX_RAW_ADDR(ea), ctx.reserved.u\1, \2);', novo)
        feitas += n
        trocas += m
        restam += novo.count('REX_ENTER_GLOBAL_LOCK();')
        if n or m:
            f.write_bytes(novo.encode('utf-8'))
    print(f'reservas: {feitas} secoes pelo endereco, {restam} com a trava global, {trocas} gravacoes condicionais')


if __name__ == '__main__':
    main()
