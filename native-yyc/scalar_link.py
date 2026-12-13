"""Conservative ARM32 linker for the pinned runner's scalar object events."""
from collections import Counter
import csv
import sys
import re
from pathlib import Path
import struct
import subprocess

LEGACY = ('floor ceil round sin cos dsin dcos lerp clamp point_distance point_direction '
          'sprite_get_width sprite_get_height sprite_get_xoffset sprite_get_yoffset sprite_get_number').split()
SCENE_CALLS = ('place_meeting place_empty instance_place distance_to_object instance_nearest '
               'collision_point collision_rectangle').split()
LEGACY += SCENE_CALLS

# The two cleanup paths are only reachable during exception unwinding or a
# failed stack canary. Neither may return through the Android runtime.
CALLS = {
    0x22cdfe0: 'linked_legacy',
    0x22ce030: 'linked_exists', 0x22ce370: 'linked_abs',
    0x22cde60: 'linked_with', 0x22cde90: 'linked_next', 0x22cdea0: 'linked_end',
    0x22cdee0: 'linked_drop',
    0x22ce010: 'linked_write_ref', 0x22ce0b0: 'linked_write',
    0x22ce1a0: 'linked_write', 0x22ce2e0: 'linked_write_ref',
    0x22ce0c0: 'linked_checked', 0x22ce210: 'linked_checked_ref',
    0x22ce320: 'linked_read_ref', 0x22ce330: 'linked_read', 0x22e7440: 'linked_read',
    0x22cbb18: 'unexpected_call', 0x8d3f44: 'unexpected_call',
    0x22cdec0: 'unexpected_call', 0x22cded0: 'yyc_release',
    0x22cde80: 'yyc_release', 0x22cde70: 'yyc_assign', 0x22cdfd0: 'yyc_assign',
    0x22ce050: 'linked_set', 0x22cdfc0: 'linked_get', 0x22ce060: 'linked_destroy',
    0x22edd30: 'chain_inherited', 0x22ce040: 'boot_compare', 0x22ce200: 'boot_truth',
    0x22ce1c0: "boot_add_int", 0x22ce0e0: "boot_subtract_value",
    0x22ce250: "scalar_plus", 0x22ce260: "scalar_mul", 0x22ce070: "boot_not_equal_int",
    0x22cdff0: 'linked_push', 0x22ce000: 'linked_pop', 0x22ecc00: 'linked_rgb',
    0x22ece60: 'linked_add', 0x22ce240: 'title_multiply', 0x22ce3d0: 'title_divide',
    0x22ed520: 'linked_sprite', 0x22edd60: 'linked_self',
    0x22ce080: 'as_real', 0x22cd57c: 'to_index', 0x22ce0d0: 'boot_subtract_int',
}
CELLS = {
    0x234983c: 'linked_global_cell', 0x2349840: 'trace_cell', 0x2349844: 'guard_cell', 0x2349848: 'owner_cell',
    0x234988c: 'epsilon_cell', 0x2349944: 'boot_true_cell', 0x23499dc: 'boot_false_cell',
}
BUILTINS = ('alarm image_speed image_index image_alpha image_angle image_blend image_xscale '
            'image_yscale sprite_index mask_index depth visible solid persistent x y speed '
            'direction hspeed vspeed gravity gravity_direction friction image_number sprite_width '
            'sprite_height id object_index xstart ystart xprevious yprevious path_index path_position timeline_index timeline_loop timeline_position timeline_running timeline_speed layer bbox_left bbox_top bbox_right bbox_bottom').split()


def symbols(elf):
    def read(flag):
        return subprocess.check_output(['arm-vita-eabi-readelf', flag, elf], text=True).splitlines()
    sizes = {}
    for line in read('-Ws'):
        v = line.split()
        if len(v)>=8 and v[3]=='FUNC' and 'gml_Object_' in v[7]:
            sizes[int(v[1],16)] = int(v[2],0)
    names = {}
    plt = {}
    for line in read('-Wr'):
        v = line.split()
        if len(v)<5: continue
        if v[2]=='R_ARM_GLOB_DAT':
            names[int(v[0],16)] = v[4]
        if v[2]=='R_ARM_JUMP_SLOT':
            plt[0x22cde40+16*len(plt)] = v[4]
    if 'event_inherited' not in plt.get(0x22edd30,''):
        raise ValueError('Unexpected PLT order')
    return sizes,names,plt


def link(image, elf, records, emit, bindings):
    sizes,names,plt = symbols(elf)
    original = {entry[0] for entry in bindings}
    ids = {key:i+1 for i,key in enumerate(BUILTINS)}
    def word(pc):
        return struct.unpack_from('<I',image,pc)[0]
    def inspect(start):
        size = sizes[start]
        end = start+size
        if not size or size%4 or end>len(image): raise ValueError(hex(start))
        loads,refs,calls = {},{},{}
        missing = set()
        targets = CALLS
        if start==0x216413c:
            targets = CALLS | {0x22edda0:'linked_random'}
        if start==0x2164420:
            targets = CALLS | {0x22ce380:'linked_max',0x22cdfe0:'linked_wrap'}
        for pc in range(start,end,4):
            w = word(pc)
            if w & 0x0e000000 == 0x0a000000:
                dest = pc+8+4*(((w&0xffffff)^0x800000)-0x800000)
                if w>>24 == 0xeb:
                    if dest==0x22ce060 and (word(pc-8),word(pc-4))!=(0xe3a02000,0xe3a03000):
                        missing.add('instance_destroy:arguments')
                    # Only snapshot allocations pass linked_free's ownership check. No
                    # general-purpose YYFree binding for other allocations.
                    if dest==0x22cdeb0 and 'linked_with' in calls.values():
                        calls[pc-start]='linked_free'
                    elif dest in targets: calls[pc-start]=targets[dest]
                    else: missing.add('call:'+plt.get(dest,hex(dest)))
                elif w&0x01000000 or not start<=dest<end:
                    missing.add('branch:'+hex(dest))
            if w&0x0ffffff0 == 0x012fff30:
                # The only accepted virtual calls are the two self slot accessors.
                reg=w&15
                if not any((word(q)&0xfff00fff)==(0xe5900000|(off)) and
                           (word(q)>>12)&15==reg for off in (8,12)
                           for q in range(max(start,pc-28),pc,4)):
                    missing.add('indirect')
            if w&0x0fff0000 == 0x059f0000:
                loads[(w>>12)&15]=pc+8+(w&4095)
            if w&0x0fff0ff0 not in (0x079f0000,0x008f0000): continue
            lit=loads.get(w&15)
            if lit is None or not start<=lit<end or lit%4 or lit-start in refs:
                missing.add('literal')
                continue
            va=(pc+8+word(lit))&0xffffffff
            symbol=names.get(va,'')
            cell=CELLS.get(va)
            if image[va:va+11]==b'gml_Object_' and w&0x0fff0ff0==0x008f0000:
                cell=f'linked_name_{start}'
            elif symbol.startswith('g_FUNC_') and symbol[7:] in LEGACY:
                cell='legacy_cell_'+symbol[7:]
            elif symbol.startswith('g_VAR_') and (not symbol.startswith('g_VAR_bbox_') or symbol[6:] in BUILTINS):
                key=symbol[6:]
                cell='linked_cell_'+str(ids.setdefault(key,len(ids)+1))
            elif va==0x235ff18 and start==0x2164420:
                cell='linked_move_wrap'
            if not cell: missing.add('data:'+(symbol or hex(va)))
            refs[lit-start]=(cell,pc-start)
        if 'owner_cell' not in (r[0] for r in refs.values()): missing.add('owner')
        if not missing and 'linked_legacy' in calls.values() and not any((c or '').startswith('legacy_cell_') for c,_ in refs.values()):
            missing.add('legacy-id')
        return missing,calls,refs

    # Resolve each inherited call against the defining object, including
    # grandparent lookups where the intermediate parent has no declaration.
    parents={int(r['object_id']):int(r['parent']) for r in records}
    # Objects with no declared events also participate in inheritance.
    parent_rows=Path('registry.inc').read_text().split('};',1)[0]
    parents.update(enumerate(map(int,re.findall(r'[{](-?\d+),\d+[}]',parent_rows))))
    owners={(int(r['object_id']),r['event'],r['subtype']):int(r['handler_va'],16) for r in records}
    inherited={addr:count for addr,_,count,_ in bindings}
    examined={}
    for row in records:
        a=int(row['handler_va'],16)
        if a in original: continue
        missing,calls,refs=examined[a]=inspect(a)
        if not missing: inherited[a]=list(calls.values()).count('chain_inherited')

    def complete(r):
        owner=int(r['object_id'])
        n=0
        while owner>=0:
            addr=owners.get((owner,r['event'],r['subtype']))
            if addr is not None:
                if addr not in inherited: return 'blocked' if not n else f'parent:{addr:#x}'
                n+=1
                if not inherited[addr]: break
            owner=parents[owner]
        return 'ready'

    counts=Counter()
    with open('link-report.csv','w',newline='') as report:
        out=csv.writer(report)
        out.writerow(['object','event','subtype','address','scalar_link','chain','dependencies'])
        for row in records:
            a=int(row['handler_va'],16)
            missing=set()
            status='wrapper'
            if a not in original:
                missing,calls,refs=examined[a]
                status='blocked' if missing else 'scalar'
                if not missing:
                    label=f'linked_{a}'
                    print(f'.section .rodata\nlinked_name_{a}: .asciz "event_{a}"\n.text')
                    emit(label,a,sizes[a],calls,refs)
                    requirements = int(any(c=='linked_global_cell' for c,_ in refs.values()))
                    if {'linked_self','linked_sprite'}.intersection(calls.values()):
                        requirements |= 2
                    scene_calls = any(c.startswith(('linked_exists','linked_with','linked_read',
                                                    'linked_checked','linked_write')) for c in calls.values())
                    if scene_calls or any(c=='legacy_cell_'+name for c,_ in refs.values() for name in SCENE_CALLS):
                        requirements |= 4
                    bindings.append((a,label,list(calls.values()).count('chain_inherited'),requirements))
            counts[status]+=1
            out.writerow([row['object'],row['event'],row['subtype'],hex(a),status,complete(row),'|'.join(sorted(missing))])
    print('.data\n.balign 4\nlinked_global_cell: .word linked_global')
    print('.data\n.balign 4\nlinked_move_wrap: .word linked_move_id\nlinked_move_id: .word 0, -1')
    for i,name in enumerate(LEGACY,1):
        print(f'legacy_cell_{name}: .word legacy_id_{name}\nlegacy_id_{name}: .word 0, {i}')
    for i in ids.values():
        print(f'linked_cell_{i}: .word linked_key_{i}\nlinked_key_{i}: .word 0, {i}')
    with open('linked_keys.inc','w') as f:
        for i,name in enumerate(LEGACY,1): print(f'#define LF_{name} {i}',file=f)
        for key in BUILTINS+['ViewWidth','SaveRoll','Action','absolute_y','State','Speed','Character_1']: print(f'#define LK_{key} {ids[key]}',file=f)
        ready=sum(complete(r)=='ready' for r in records)
        print(f'#define LINKED_CHAINS {ready}',file=f)
    print('.text')
    print('Scalar linker:',dict(counts),file=sys.stderr)
