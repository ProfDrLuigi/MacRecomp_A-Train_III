#!/usr/bin/env python3
"""Build a separate, statically translated AT Construction Set from the local disk."""
import json,subprocess,sys
from pathlib import Path
import machfs,macresources,struct
v=machfs.Volume()
v.read(next(Path("work/a-train-and-cs").glob("*/*ConstructionSet.dsk")).read_bytes())
rs=v["AT Construction Set"].rsrc
# Keep the supplemental notes supplied on the original local disk.
help_dir=Path("work/manual/help")
help_dir.mkdir(parents=True,exist_ok=True)
(help_dir/"late-notes.txt").write_text(v["Late Notes"].data.decode("mac_roman").replace("\r","\n").replace("\x7f",""),encoding="utf-8")
data,resmap=struct.unpack_from(">II",rs)
tl=resmap+struct.unpack_from(">H",rs,resmap+24)[0]
resources={}
for i in range(struct.unpack_from(">H",rs,tl)[0]+1):
 typ,n,ref=struct.unpack_from(">4sHH",rs,tl+2+8*i)
 group=resources[typ.decode("mac_roman")]={}
 for j in range(n+1):
  rid,_,at=struct.unpack_from(">hhI",rs,tl+ref+12*j)
  pos=data+(at&0xffffff)
  size=struct.unpack_from(">I",rs,pos)[0]
  group[rid]=rs[pos+4:pos+4+size]

out=Path('work/atcs')
for d in ['code','gen','reloc']: (out/d).mkdir(exist_ok=True,parents=True)
(out/'ATCS.rsrc').write_bytes(rs)

# CODE 1 / 4b1c and 4b58. The map stores the high and low tile bytes
# separately. The other resources count input bytes instead of output.
def unpack_example(src,limit=None):
 buf=bytearray()
 pos=0
 while (len(buf)<limit if limit else pos<len(src)):
  value=src[pos]
  pos+=1
  count=1
  if (limit-len(buf)>2 if limit else pos+1<len(src)) and value==src[pos]:
   count=src[pos+1] or 256
   pos+=2
  buf.extend([value]*count)
 if limit: assert len(buf)==limit
 return buf,pos
def unpack_tilemap(data):
 result=bytearray(14336)
 result[::2],n=unpack_example(data,7168)
 result[1::2],m=unpack_example(data[n:],7168)
 assert n+m==len(data)
 return result

# Reproduce the Construction Set installer in the build tree. Its original
# startup path assumes that it may create files beside the application.
sizes=dict(MP=14336,MT=7168,AB=7680,AC=7168,AR=3584,CK=1792,PT=8192,ST=4352,TR=648,SA=7040,FC=120)
examples=out/'Examples'
examples.mkdir(exist_ok=True)
menu=struct.pack(">H8xI",133,0xff)+b"\x08Examples"
for number in range(1,7):
 entries=[]
 for prefix,size in sizes.items():
  data=resources[prefix+'mc'][number]
  if prefix=='MP': data=unpack_tilemap(data)
  elif prefix!='FC': data,_=unpack_example(data)
  if len(data)!=size: raise ValueError(f"Example {number}: invalid {prefix} length")
  # As in the original save command, omit unused AB padding on disk.
  if prefix=='AB': data=data[:7168]
  entries.append(macresources.Resource((prefix+'ms').encode(),0,data=bytes(data)))
 (examples/f"Example_{number}.atrain").write_bytes(macresources.make_file(entries))
 menu+=b"\x09Example "+str(number).encode()+bytes(4)
# Example_7 is the blank template saved with the editor's Clear All command.
# The runtime hides this entry from the classic presentation.
menu+=b"\x09Empty Map"+bytes(5)

for n,raw in resources['CODE'].items(): (out/f'code/CODE_{n}.bin').write_bytes(raw)
assert resources['LDEF'][200]==Path('work/atrain-original/rsrc/LDEF_200.bin').read_bytes()
def run(*args):
 subprocess.run([sys.executable,'-B',*args],check=True)
run('work/prepare_mpw.py',out/'code',out/'reloc')
jt=out/'reloc/jumptable.json'
info=json.loads(jt.read_text())
seg={int(i):s for i,s in info['segments'].items()}
lines=['#define IMAGE_A5 0x100000u',f"#define IMAGE_JT_OFFSET {info['jt_offset']}"]
lines.extend(f"void register_seg_{i}(uint32_t base);" for i in sorted(seg))
lines.append("static const uint8_t example_menu[] = {"+",".join(map(str,menu))+"};")
lines.append("static const struct { unsigned id; uint32_t base,size; void (*register_fns)(uint32_t); } segments[] = {")
for i in sorted(seg):
 lines.append("  {%d, 0x%xu, %d, register_seg_%d},"%(i,seg[i]['base'],seg[i]['size'],i))
lines.extend(["};","static const struct { uint32_t offset,target; } jump_entries[] = {"])
for e in info['entries']:
 lines.append("  {0x%xu, 0x%xu},"%(e['a5_offset'],seg[e['segment']]['base']+e['offset']))
lines.append("};")
(out/'image_layout.h').write_text('\n'.join(lines)+'\n')
# MPW switch tables. The indexed JMP is relative to its extension
# word. Take the case count from CMP, including tables with a late first case.
import re
binary=(out/'reloc/CODE_1.bin').read_bytes()[4:]
targets=set()
tables=[]
for match in re.finditer(rb'\x4e\xfb[\x00\x10\x20\x30\x40\x50\x60\x70]\x00',binary):
 addr=match.end()
 if addr%2: continue
 assert binary[addr-5]==6
 count=None
 for off in range(addr-14,addr-26,-2):
  if binary[off]==12 and binary[off+1]&0xc0 in [0x40,0x80]:
   size=4 if binary[off+1]&0x80 else 2
   count=int.from_bytes(binary[off+2:off+2+size],'big')+1
   break
 if addr==0x1eb70: count=7
 assert count and count<=64,(hex(addr),count)
 tables.append((addr,count))
 for rel in struct.unpack_from(f'>{count}h',binary,addr):
  dest=addr-2+rel
  assert dest%2==0 and addr+2*count<=dest<len(binary),(hex(addr),hex(dest))
  targets.add(dest)
assert len(tables)==50
(out/'verified_jump_tables.json').write_text(json.dumps({1:dict(tables=tables,targets=sorted(targets))},indent=2))
for i in sorted(seg):
 extra={1:['0x14e2','0x32ea','0x52d2','0x553a','0x564c','0x2fc88'],4:['0xc4'],6:['--ranges','0:0x4c','0x5a:0xa2','0xb6:0x100','0x10a:0x154','0x166:0x19a'],10:['0x1c0','0x178']}.get(i,[])
 run('work/lift_mpw.py',jt,str(i),out/'gen',*extra)
