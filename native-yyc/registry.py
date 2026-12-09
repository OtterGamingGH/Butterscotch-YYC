"""Generate Sonic 1.2.8's native object-event registry from OBJT and ELF symbols."""
import csv
from pathlib import Path
import re
import struct
import subprocess
import sys

def build(data_path, elf_path, output):
    data=Path(data_path).read_bytes()
    def u(pos):
        return struct.unpack_from('<I',data,pos)[0]
    def i(pos):
        return struct.unpack_from('<i',data,pos)[0]
    def ptrs(pos):
        return struct.unpack_from(f'<{u(pos)}I',data,pos+4)
    if data[:4]!=b'FORM':
        raise ValueError('Unrecognized GameMaker data')
    pos=8
    while pos+8<=len(data) and data[pos:pos+4]!=b'OBJT':
        pos+=8+u(pos+4)
    if data[pos:pos+4]!=b'OBJT':
        raise ValueError('Missing OBJT')
    objects=ptrs(pos+8)
    def name(obj):
        start=u(obj)
        return data[start:data.index(0,start)].decode('utf-8')
    names=[name(obj) if obj else '' for obj in objects]
    symbols={}
    for line in subprocess.check_output(['arm-vita-eabi-nm','-D','--defined-only',elf_path],text=True).splitlines():
        m=re.fullmatch(r'([0-9a-f]+) [TW] _Z\d+gml_Object_(.+)P9CInstanceS0_',line)
        if m:
            symbols[m[2]]=int(m[1],16)
    kinds=['Create','Destroy','Alarm','Step','Collision','Keyboard','Mouse','Other','Draw','KeyPress','KeyRelease','Trigger','CleanUp','Gesture','PreCreate']
    metadata=[]
    declarations=[]
    with (output/'events.csv').open('w',newline='') as f:
        writer=csv.writer(f)
        writer.writerow(['object_id','object','parent','event','subtype','action_code_id','handler_va'])
        for idx,obj in enumerate(objects):
            parent=i(obj+28) if obj else -1
            metadata.append((parent,len(declarations)))
            if not obj: continue
            groups=ptrs(obj+84+8*u(obj+68))
            if len(groups)!=15: raise ValueError(f'Unsupported object layout: {idx}')
            for typ,group in enumerate(groups):
                for event in ptrs(group):
                    sub=u(event)
                    actions=ptrs(event+4)
                    if len(actions)!=1: raise ValueError(f'Unexpected action count: {idx}/{typ}/{sub}')
                    suffix=names[sub] if typ==4 else sub
                    symbol=f'{names[idx]}_{kinds[typ]}_{suffix}'
                    if symbol not in symbols:
                        raise ValueError(f"Missing native event: {symbol}")
                    addr=symbols[symbol]
                    declarations.append((typ,sub,addr))
                    writer.writerow([idx,names[idx],parent,kinds[typ],sub,i(actions[0]+32),hex(addr) if addr else ''])
    for idx in range(len(metadata)):
        visited=set()
        parent=idx
        while parent>=0:
            if parent>=len(metadata) or parent in visited or len(visited)>=32:
                raise ValueError(f'Unsupported object inheritance at {idx}')
            visited.add(parent)
            parent=metadata[parent][0]
    with (output/'registry.inc').open('w') as f:
        print('static const struct { short parent; unsigned short start; } objects[] = {',file=f)
        for parent,start in metadata+[(-1,len(declarations))]:
            if start>65535: raise ValueError('Registry exceeds 16-bit index')
            print(f'{{{parent},{start}}},',file=f)
        print('};\nstatic const struct { unsigned short type,sub; unsigned address; } handlers[] = {',file=f)
        for typ,sub,addr in declarations:
            print(f'{{{typ},{sub},{addr:#x}}},',file=f)
        print('};',file=f)
        print(f'enum {{ FLOAT_ID={names.index("parFloat")} }};',file=f)
    print(f'{len(objects)} objects, {len(declarations)} declared events, {sum(bool(a) for t,s,a in declarations)} mapped ARM symbols')
if __name__=='__main__':
    build(sys.argv[1],sys.argv[2],Path(sys.argv[3]))
