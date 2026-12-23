#!/usr/bin/env python3
"""AOT translation of a code module observed during normal resource loading."""
import hashlib
from pathlib import Path
import sys
import lift_mpw

raw=Path(sys.argv[1]).read_bytes()
code_end=int(sys.argv[2],0)
output=Path(sys.argv[3])
if not 0<code_end<=len(raw):
    raise ValueError("Invalid executable range")
name, c, start, end=lift_mpw.lift.lift_function(raw[:code_end], 11, 0, code_end)
lines=['#include "macrecomp/m68k.h"', 'static uint32_t g_seg_base;',c,
       'void register_loaded_audio_driver(uint32_t base){',
       '    g_seg_base=base;',
       f'    m68k_register(base+0x{start:x}u,base+0x{end:x}u,{name});','}']
output.write_text("\n".join(lines)+"\n")
digest=hashlib.sha256(raw).digest()
header=output.parent.parent/"atrain-diagnostic"/"loaded_module_signature.h"
header.write_text("#include <stdint.h>\n"+
    f"#define AUDIO_DRIVER_SIZE {len(raw)}u\n"+
    "static const uint8_t audio_driver_sha256[32]={"+",".join(f"0x{b:02x}" for b in digest)+"};\n"+
    "void register_loaded_audio_driver(uint32_t base);\n")
print("Loaded module instruction statistics:",lift_mpw.lift.STAT)
