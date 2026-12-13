"""Relink audited no-op and inherited-only bodies from the event registry."""
import csv
from scalar_link import link
import struct
from pathlib import Path

def generate(image, registry, emit, elf):
    def u(pos):
        return struct.unpack_from('<I',image,pos)[0]
    def relative(pc,target):
        return (pc+8+u(target)) & 0xffffffff
    def call(pc):
        instruction=u(pc)
        if instruction>>24 != 0xeb: return None
        offset=(instruction & 0xffffff)<<2
        if offset & 0x2000000: offset-=0x4000000
        return pc+8+offset
    inherited=[0x2120790,0x22801ec]
    leaf=0x2161c30
    got=[(0x20,0x88,'trace_cell'),(0x2c,0x8c,'guard_cell'),(0x38,0x90,'owner_cell')]
    bindings=[]
    records=list(csv.DictReader(Path(registry).open()))
    for row in records:
        a=int(row['handler_va'],16)
        name='wrap_'+str(a)
        if image[a:a+20]==image[leaf:leaf+20] and relative(a+8,a+20)==relative(leaf+8,leaf+20):
            emit(name,a,24,{}, {20:('owner_cell',8)})
            bindings.append((a,name,False,0))
            continue
        def matches(base):
            for off in range(0,0x84,4):
                if off in (0x54,0x74,0x80):
                    if call(a+off)!=call(base+off): return False
                elif u(a+off)!=u(base+off): return False
            return all(relative(a+pc,a+lit)==relative(base+pc,base+lit) for pc,lit,_ in got)
        if not any(matches(b) for b in inherited): continue
        string=relative(a+0x1c,a+0x84)
        label=name+'_label'
        raw=image[string:image.index(0,string)+1]
        print('.section .rodata\n'+label+': .byte '+','.join(map(str,raw))+'\n.text')
        refs={lit:(cell,pc) for pc,lit,cell in got}
        refs[0x84]=(label,0x1c)
        emit(name,a,0x94,{0x54:'chain_inherited'},refs)
        bindings.append((a,name,True,0))
    link(image, elf, records, emit, bindings)
    # The per-handler body is pinned by the ELF hash and all relocation targets above.
    with Path('wrappers.inc').open('w') as f:
        for _,name,_,_ in bindings:
            print(f'extern void {name}(void *,void *);',file=f)
        print('static const struct { unsigned address; void (*fn)(void*,void*); int inherited,requirements; } bindings[]={',file=f)
        for a,name,inherit,requirements in sorted(bindings):
            print(f'{{{a:#x},{name},{int(inherit)},{requirements}}},',file=f)
        print('};',file=f)
