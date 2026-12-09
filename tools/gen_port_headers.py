#!/usr/bin/env python3
"""Write the two generated headers the native Source Port host needs (hle_decls.h, guest_symbols.h) from the
symbol map and the HLE list alone, as port/recomp/recomp.py writes them, without the game's DOL.

The native host (port/linux/full, the Windows melee_source) runs melee_game, not translated code: it only needs
these declarations and the guest symbol addresses, which recomp.py derives from GALE01_symbols.txt and
hle_list.txt. That lets the Stage Builder fork's CI build the host with no game data.

Usage: python3 tools/gen_port_headers.py OUT_DIR
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "port" / "recomp"))
from symbols import SymbolMap  # noqa: E402
from recomp import c_ident  # noqa: E402


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    symbols = SymbolMap(str(ROOT / "port/recomp/GALE01_symbols.txt"))
    hle = set()
    for line in open(ROOT / "port/recomp/hle_list.txt", encoding="utf-8"):
        line = line.split("#", 1)[0].strip()
        if line:
            hle.add(line)
    hle_funcs = {n for n in hle if n in symbols.by_name}

    text = ["// Generated. HLE overrides referenced by generated code.\n#pragma once\n#include \"ppc.h\"\nnamespace hle {\n"]
    for name in sorted(hle_funcs):
        text.append("void %s(ppc::Context& c, uint8_t* m);\n" % name)
    text.append("}\n")
    (out / "hle_decls.h").write_text("".join(text))

    text = ["// Generated guest symbol addresses.\n#pragma once\n#include <cstdint>\nnamespace gs {\n"]
    used = set()
    for addr, name in sorted(symbols.names.items()):
        ident = c_ident(name)
        if ident in used:
            ident = "%s_%08X" % (ident, addr)
        used.add(ident)
        text.append("constexpr uint32_t %s = 0x%08Xu;\n" % (ident, addr))
    text.append("}\n")
    (out / "guest_symbols.h").write_text("".join(text))
    print("wrote %s/hle_decls.h (%d HLE functions) and guest_symbols.h (%d symbols)" % (out, len(hle_funcs), len(symbols.names)))


if __name__ == "__main__":
    main()
