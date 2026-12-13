"""Relink supported ARM event bodies from the pinned Sonic 1.2.8 binary."""
import hashlib
from pathlib import Path
import struct
import sys

image = Path(sys.argv[1]).read_bytes()
if hashlib.sha256(image).hexdigest() not in {
    '0707d7a22d3c1c62158971f741c10c4907d017a80bdc4748b8ba813e03478d6a',
    'e938c3235904f7828a8231e98a516225e724e8998acec2caa5f352527ec2c319',
}:
    sys.exit('This experiment requires the supported Sonic ARM32 runner (see README).')
print('.syntax unified\n.arm\n.text')
def function(name, start, size, targets, literals):
    print(f'.balign 8\n.global {name}\n.type {name}, %function\n{name}:')
    for offset in range(0, size, 4):
        word, = struct.unpack_from('<I', image, start + offset)
        if offset in literals:
            # The original PC-relative load fetches a pointer via a GOT cell.
            cell, pc = literals[offset]
            print(f'.word {cell} - ({name} + {pc} + 8)')
        elif word >> 24 == 0xeb:
            target = targets.get(offset, 'unexpected_call')
            print(f'bl {target}')
        else:
            print(f'.word 0x{word:08x}')
    print(f'.size {name}, .-{name}')

for suffix, addition in [('original', 'yy_add'), ('bridge', 'bs_add'), ('object', 'object_add')]:
    function('float_' + suffix, 0x2120008, 0xc4, {0x74: addition},
             {0xb0: ('trace_cell', 0x1c), 0xb4: ('guard_cell', 0x28),
              0xb8: ('owner_cell', 0x38), 0xbc: ('float_name', 0x50),
              0xc0: ('timer_cell', 0x54)})
    function('tails_' + suffix, 0x200af38, 0xc4, {0x78: addition},
             {0xb0: ('tails_name', 0x1c), 0xb4: ('trace_cell', 0x20),
              0xb8: ('guard_cell', 0x2c), 0xbc: ('owner_cell', 0x3c),
              0xc0: ('index_cell', 0x50)})
function('yy_add', 0xedee64, 0x144, {}, {0x138: ('guard_cell', 0x1c)})
print('.section .rodata\nfloat_name: .asciz "parFloat Step"\ntails_name: .asciz "objGameStartTails Step"')
print('.data\n.balign 4')
for key in ('guard', 'trace', 'owner', 'timer', 'index'):
    print(f'{key}_cell: .word probe_{key}')

# These mappings are file virtual addresses. Internal branches stay in place.
def event(name, base, size, calls, refs):
    function(name, base, size, {pc-base: target for pc, target in calls.items()},
             {lit-base: (cell, pc-base) for lit, cell, pc in refs})

print('.text')
event('float_precreate', 0x2120790, 0x94, {0x21207e4: 'inherited'},
      [(0x2120814, 'float_name', 0x21207ac), (0x2120818,'trace_cell',0x21207b0),
       (0x212081c,'guard_cell',0x21207bc),(0x2120820,'owner_cell',0x21207c8)])
event('float_create', 0x211fd10, 0x174, {0x211fdfc:'scalar_assign'},
      [(0x211fe6c,'float_name',0x211fd30),(0x211fe70,'trace_cell',0x211fd34),
       (0x211fe74,'guard_cell',0x211fd40),(0x211fe78,'owner_cell',0x211fd50),
       (0x211fe7c,'timer_cell',0x211fd64),(0x211fe80,'destroy_cell',0x211fdc4)])
event('float_alarm', 0x211ff24, 0xe4, {0x211ffa0:'scalar_truth',0x211ffc4:'destroy_self'},
      [(0x211fff4,'float_name',0x211ff48),(0x211fff8,'trace_cell',0x211ff50),
       (0x211fffc,'guard_cell',0x211ff5c),(0x2120000,'owner_cell',0x211ff6c),
       (0x2120004,'destroy_cell',0x211ff7c)])

draw_calls = {0x2120258:'scalar_assign',0x2120358:'legacy_call',0x21203a0:'scalar_mul',
              0x21203f0:'scalar_plus',0x21204a4:'draw_sprite',
              0x21202d4:'to_index',0x2120304:'to_index'}
draw_calls.update(dict.fromkeys([0x21201d4,0x21201fc,0x2120220,0x2120248,0x2120284,0x21202a8], 'read_property'))
draw_calls.update(dict.fromkeys([0x21202c0,0x21202f0,0x2120320,0x2120408,0x212042c,0x2120450], 'as_real'))
cells = ['float_name','trace_cell','guard_cell','owner_cell','timer_cell','sprite_cell',
         'image_cell','x_cell','y_cell','sx_cell','sy_cell','sin_cell']
uses = [0x21200f0,0x2120100,0x212010c,0x2120118,0x2120184,0x21201b8,0x21201dc,
        0x2120204,0x2120228,0x2120260,0x212028c,0x2120334]
event('float_draw',0x21200cc,0x624,draw_calls,
      [(0x21206c0+i*4,cell,uses[i]) for i,cell in enumerate(cells)])
print('.data\n.balign 4')
for i, key in enumerate(['destroy','sprite','image','x','y','sx','sy','sin'], 30):
    print(f'{key}_cell: .word id_{key}\nid_{key}: .word 0, {i}')
from wrappers import generate
print('.text')
generate(image, 'events.csv', function, sys.argv[1])

# Compare native scalar math with the actual runner bodies. Both sides use
# Vita libm at the OS boundary, as in the game's loader.
print('.text')
for name,base,size,extra,literals in [
    ('sin',0xac915c,0x58,{0x20:'soft_sin'},{0x54:('epsilon_cell',0x34)}),
    ('cos',0xac927c,0x64,{0x2c:'soft_cosf'},{0x60:('epsilon_cell',0x40)}),
    ('tan',0xac93a4,0x58,{0x20:'soft_tan'},{0x54:('epsilon_cell',0x34)}),
    ('abs',0xac8e6c,0x30,{},{}),
    ('floor',0xac8ed4,0x2c,{0x20:'soft_floor'},{}),
    ('ceil',0xac8f00,0x2c,{0x20:'soft_ceil'},{}),
]:
    function('stock_'+name,base,size,{0x1c:'reference_get',**extra},literals)
print('.data\n.balign 4\nepsilon_cell: .word bridge_epsilon')

print('.text')
for name,base in [('rwz_lift',0x20f99f4),('rwz_circle',0x1bd1edc)]:
    function(name,base,0x1b4,
             {0xa4:'lift_push',0xb0:'lift_sub',0xbc:'lift_pop',0xf4:'lift_compare',0x148:'lift_add_int'},
             {0x198:('float_name',0x20),0x19c:('trace_cell',0x24),0x1a0:('guard_cell',0x30),
              0x1a4:('owner_cell',0x40),0x1a8:('angle_cell',0x58),
              0x1ac:('speed_cell',0x88),0x1b0:('epsilon_cell',0xc4)})
print('.data\n.balign 4\nangle_cell: .word id_angle\nid_angle: .word 0,38\nspeed_cell: .word id_speed\nid_speed: .word 0,39')

# rmStart's objImageSpeedRing writes two scalar instance fields. Keep its
# compiled branches and redirect only the audited runtime references.
print('.section .rodata\nring_create_name: .asciz "objImageSpeedRing Create"')
print('ring_step_name: .asciz "objImageSpeedRing Begin Step"')
print('.text')
event('ring_create', 0x20f7b78, 0x154,
      {0x20f7c08: 'ring_release_value', 0x20f7c60: 'ring_release_value'},
      [(0x20f7cb4, 'trace_cell', 0x20f7b98), (0x20f7cb8, 'guard_cell', 0x20f7ba4),
       (0x20f7cbc, 'owner_cell', 0x20f7bb4), (0x20f7cc0, 'ring_create_name', 0x20f7bcc),
       (0x20f7cc4, 'ring_frame_cell', 0x20f7bd0), (0x20f7cc8, 'ring_rate_cell', 0x20f7c24)])
event('ring_step', 0x20f7ccc, 0x23c,
      {0x20f7d84: 'ring_subtract', 0x20f7da8: 'lift_compare',
       0x20f7ddc: 'ring_release_value', 0x20f7e24: 'ring_push',
       0x20f7e30: 'scalar_plus', 0x20f7e38: 'ring_pop', 0x20f7e7c: 'ring_release_value'},
      [(0x20f7ee8, 'ring_step_name', 0x20f7cec), (0x20f7eec, 'trace_cell', 0x20f7cf4),
       (0x20f7ef0, 'guard_cell', 0x20f7d00), (0x20f7ef4, 'owner_cell', 0x20f7d10),
       (0x20f7ef8, 'ring_frame_cell', 0x20f7d20), (0x20f7efc, 'ring_rate_cell', 0x20f7d50),
       (0x20f7f00, 'epsilon_cell', 0x20f7d8c), (0x20f7f04, 'guard_cell', 0x20f7e9c)])
print('.data\n.balign 4\nring_frame_cell: .word id_ring_frame\nid_ring_frame: .word 0,40')
print('ring_rate_cell: .word id_ring_rate\nid_ring_rate: .word 0,41')

from boot_extract import emit_boot
emit_boot(image, event)
