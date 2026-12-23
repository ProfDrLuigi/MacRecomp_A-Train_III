#!/usr/bin/env python3
from pathlib import Path
import hashlib
import lift_mpw
raw=Path("work/atrain-original/rsrc/LDEF_200.bin").read_bytes()
ranges=[(0,0x42),(0x4a,0x4e),(0x4e,0x184)]
fns=[lift_mpw.lift.lift_function(raw,12,a,b) for a,b in ranges]
lines=['#include "macrecomp/m68k.h"','static uint32_t g_seg_base;']
lines.extend(code for _,code,_,_ in fns)
lines.extend(['void register_loaded_list_definition(uint32_t base){','g_seg_base=base;'])
lines.extend(f"m68k_register(base+0x{a:x},base+0x{b:x},{name});" for name,_,a,b in fns)
lines.append('}')
Path("work/atrain-generated/code_list_definition.c").write_text("\n".join(lines)+"\n")
digest=hashlib.sha256(raw).digest()
Path("work/atrain-diagnostic/list_definition_signature.h").write_text(f"#define LIST_DEFINITION_SIZE {len(raw)}u\nstatic const uint8_t list_definition_sha256[32]={{"+",".join(f"0x{b:02x}" for b in digest)+"};\nvoid register_loaded_list_definition(uint32_t base);\n")
print(lift_mpw.lift.STAT)
