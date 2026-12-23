#!/usr/bin/env python3
"""Normalize classic Mac MPW near/far CODE resources for a static C lifter."""
import json
import struct
import sys
from pathlib import Path

def u32(data, offset):
    return struct.unpack_from(">I", data, offset)[0]

def relocations(data, start, code_end):
    if not start:
        return []
    cursor, address = start, 0
    result = []
    while cursor < len(data):
        first = data[cursor]
        cursor += 1
        if first == 0:
            next_byte = data[cursor]
            if not next_byte:
                return result
            if not next_byte & 0x80:
                raise ValueError("Invalid long relocation")
            words = u32(data, cursor) & 0x7fffffff
            cursor += 4
        elif first & 0x80:
            words = ((first & 0x7f) << 8) | data[cursor]
            cursor += 1
        else:
            words = first
        address += words * 2
        if not 40 <= address <= code_end - 4:
            raise ValueError(f"Relocation out of code: {address:x}")
        result.append(address)
    raise ValueError("Unterminated relocation table")

def main(source, output):
    output.mkdir(parents=True, exist_ok=True)
    a5 = 0x100000
    segments = {}
    total = 0
    for path in sorted(source.glob("CODE_*.bin")):
        sid = int(path.stem.split("_")[1])
        if not sid:
            continue
        data = bytearray(path.read_bytes())
        far = data[:2] == b"\xff\xff"
        header = 40 if far else 4
        base = 0x200000 + sid * 0x40000
        a5_reloc, seg_reloc = (u32(data, 20), u32(data, 28)) if far else (0, 0)
        code_end = min([len(data)] + [o for o in (a5_reloc, seg_reloc) if o])
        internal = set()
        counts = []
        for table, add in ((a5_reloc, a5), (seg_reloc, base)):
            sites = relocations(data, table, code_end)
            counts.append(len(sites))
            for at in sites:
                value = u32(data, at)
                if table == seg_reloc and table and data[at-2:at] in (b"\x4e\xb9", b"\x4e\xf9"):
                    if value < code_end-header and value % 2 == 0:
                        internal.add(value)
                struct.pack_into(">I", data, at, (value + add) & 0xffffffff)
        payload = data[header:code_end]
        (output / path.name).write_bytes(b"\0"*4 + payload)
        segments[sid] = {"base": base, "header": header, "size": len(payload),
                         "a5_relocations": counts[0], "segment_relocations": counts[1],
                         "internal_entries": sorted(internal)}
        total += sum(counts)
    code0 = (source / "CODE_0.bin").read_bytes()
    above, below, length, offset = struct.unpack_from(">4I", code0)
    entries, far = [], False
    for i in range(0, length, 8):
        first, second, tail = struct.unpack_from(">HHI", code0, 16+i)
        if second == 0xffff:
            far = True
            continue
        if far and second == 0xa9f0:
            sid, target = first, tail - segments[first]["header"]
        elif second == 0x3f3c and tail & 0xffff == 0xa9f0:
            sid, target = tail >> 16, first
        else:
            raise ValueError("Unsupported jump entry")
        if not 0 <= target < segments[sid]["size"] or target & 1:
            raise ValueError(f"Invalid jump target {sid}:{target:x}")
        entries.append({"idx": i//8, "offset": target, "segment": sid,
                        "thunk": True, "a5_offset": offset+i+2})
    (output / "CODE_0.bin").write_bytes(code0)
    manifest = {"a5": a5, "above_a5": above, "below_a5": below,
                "jt_offset": offset, "jt_len": length, "entries": entries,
                "segments": segments, "relocations": total}
    (output / "jumptable.json").write_text(json.dumps(manifest, indent=2)+"\n")
    print(f"{len(segments)} segments; {len(entries)} jump entries; {total} relocations; {sum(s['size'] for s in segments.values())} executable-region bytes")
    for n,s in sorted(segments.items()):
        print(n,s["size"],s["a5_relocations"],s["segment_relocations"],len(s["internal_entries"]))
if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
