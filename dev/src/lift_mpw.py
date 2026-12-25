#!/usr/bin/env python3
"""Invoke the generic lifter with relocated absolute calls and no title-specific dispatch table."""
import json
from pathlib import Path
import re
import sys
sys.path.insert(0,str(Path(__file__).parent/"macrecomp"/"tools"))
import lift68k as lift

def absolute_dispatch(original, method):
    def convert(operand):
        match = re.fullmatch(r"\$([0-9a-fA-F]+)\.(w|l)", operand.strip())
        if match:
            addr = int(match.group(1),16)
            if match.group(2) == "w" and addr & 0x8000:
                addr |= 0xffff0000
            return f"{method}(0x{addr:x}u);"
        result = original(operand)
        if result is not None:
            return result
        effective = lift.parse(operand, 4)
        if effective is not None and effective.addr is not None and not effective.pre and not effective.post:
            return f"{method}({effective.addr});"
        return None
    return convert

lift.indirect_call = absolute_dispatch(lift.indirect_call, "m68k_call")
lift.indirect_jump = absolute_dispatch(lift.indirect_jump, "m68k_jump")
lift.DISPATCH_A5 = {}

original_emit_inner = lift.emit_inner

def emit_status_register(ins, targets):
    mnemonic = ins.mnemonic.split(".")[0]
    ops = [v.strip() for v in lift.ops_of(ins)]
    if len(ops) == 2 and ops[1] in ("ccr", "sr") and mnemonic in ("andi", "ori", "eori"):
        source = lift.parse(ops[0], 2)
        if source is not None:
            reg = ops[1]
            operator = {"andi": "&", "ori": "|", "eori": "^"}[mnemonic]
            return [f"m68k_set_{reg}(m68k_get_{reg}() {operator} ({source.r}));"], False
    if len(ops) == 2 and mnemonic == "move" and ops[0] in ("ccr", "sr"):
        dest = lift.parse(ops[1], 2)
        if dest is not None and dest.w is not None:
            return dest.pre + [dest.w(f"m68k_get_{ops[0]}()")] + dest.post, False
    if len(ops) == 2 and mnemonic == "move" and ops[1] in ("ccr", "sr"):
        source = lift.parse(ops[0], 2)
        if source is not None:
            return source.pre + [f"m68k_set_{ops[1]}({source.r});"] + source.post, False
    return original_emit_inner(ins, targets)

lift.emit_inner = emit_status_register

def main():
    jt_file = Path(sys.argv[1])
    sid = int(sys.argv[2])
    manifest = json.loads(jt_file.read_text())
    if "--ranges" in sys.argv:
        ranges = [tuple(int(v,0) for v in pair.split(":")) for pair in sys.argv[sys.argv.index("--ranges")+1:]]
        code = (jt_file.parent/f"CODE_{sid}.bin").read_bytes()[4:]
        funcs = [lift.lift_function(code,sid,a,b) for a,b in ranges]
        output = Path(sys.argv[3])/f"code_{sid}.c"
        lines = ['#include "macrecomp/m68k.h"', 'static uint32_t g_seg_base;']
        lines += [c for _,c,_,_ in funcs]
        lines += [f"void register_seg_{sid}(uint32_t base){{", "g_seg_base=base;"]
        lines += [f"m68k_register(base+0x{a:x},base+0x{b:x},{name});" for name,_,a,b in funcs]
        lines += ["}"]
        output.write_text("\n".join(lines))
        print("Validated ranges:",ranges,"instruction statistics:",lift.STAT)
        sys.exit(0)
    entries = manifest["segments"][str(sid)]["internal_entries"] + [int(v,0) for v in sys.argv[4:]]
    verified_path=Path(__file__).parent/"verified_jump_tables.json"
    editor = jt_file.parent.parent.name == "atcs"
    if editor: verified_path = jt_file.parent.parent/"verified_jump_tables.json"
    if verified_path.exists():
        verified=json.loads(verified_path.read_text()).get(str(sid),{})
        entries=sorted(set(entries)|set(verified.get("targets",[])))
    trusted = set(entries) | {e["offset"] for e in manifest["entries"] if e["segment"] == sid}
    check = lift.not_68000
    lift.not_68000 = lambda code, start: start not in trusted and check(code,start)
    sys.argv = ["lift68k",str(jt_file.parent/f"CODE_{sid}.bin"),"--seg",str(sid),
                "--jt",str(jt_file),"-o",sys.argv[3],"--entry",",".join(hex(e) for e in entries)]
    lift.main()
    if sid == 2 and not editor:
        # Keep the game's picture loading, durations in D0 and cleanup. Its
        # busy waits read the low-memory clock without yielding to the host.
        # D7 remembers a click through the final title draw (menu backdrop).
        output = Path(sys.argv[sys.argv.index("-o") + 1]) / "code_2.c"
        translated = '#include "macrecomp/toolbox.h"\n' + output.read_text()
        for address, action in (
            ("e86", "SET_DB(7,plat_intro_wait(M.d[0])); goto Le9c;"),
            ("ebc", "SET_DB(7,plat_intro_wait(M.d[0])); goto Led2;"),
            # Recompute the port rectangle before replaying the first image.
            ("f20", "if((uint8_t)M.d[7] || plat_intro_wait(M.d[0])) goto Lf36; goto Le0a;"),
        ):
            marker = f"L{address}:;\n  /* 0{address} move.l d0, -(a7) */"
            if translated.count(marker) != 1:
                raise ValueError(f"Unexpected A-Train intro at {address}")
            translated = translated.replace(marker, f"L{address}:;\n  {action}")
        output.write_text(translated)
    if sid == 2 and editor:
        # The two original startup pictures use a private screen port.
        # Complete just their Button waits without injecting mouse events.
        output = Path(sys.argv[sys.argv.index("-o") + 1]) / "code_2.c"
        translated = output.read_text()
        for address in ("10b0", "10e6", "115e"):
            trap = f"L{address}:;\n  m68k_trap(0xa974);"
            if translated.count(trap) != 1:
                raise ValueError(f"Unexpected Construction Set intro at {address}")
            translated = translated.replace(trap, f"L{address}:;\n  m68k_w8(M.a[7],1);")
        output.write_text(translated)
    if sid == 2:
        # The original map renderer allocates its offscreen buffer once.
        # Reserve capacity for live display changes, including its extra
        # scratch scanline, through the original allocation routine.
        output = Path(sys.argv[sys.argv.index("-o") + 1]) / "code_2.c"
        translated = output.read_text()
        capacities=(("f8600",1920),("f85fe",1200)) if editor else (("f8f50",1920),("f8f4e",1200))
        for address, capacity in capacities:
            old = f"{{ uint32_t _r=(uint16_t)M.d[0];  m68k_w16(0x{address}u,_r); fl_logic(_r,2); }}"
            new = f"{{ uint32_t _r={capacity}u;  m68k_w16(0x{address}u,_r); fl_logic(_r,2); }}"
            if translated.count(old) != 1:
                raise ValueError(f"Original offscreen allocation changed at {address}")
            translated = translated.replace(old, new)
        output.write_text(translated)

if __name__ == "__main__":
    main()
