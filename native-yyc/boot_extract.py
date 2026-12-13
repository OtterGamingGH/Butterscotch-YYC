"""Link audited room/object functions and constants from Sonic's ARM32 build."""

import re
import struct
from pathlib import Path


def emit_boot(image, event):
    def offset(address):
        phoff, = struct.unpack_from('<I', image, 28)
        entsize, count = struct.unpack_from('<HH', image, 42)
        for i in range(count):
            kind, start, va, _, size = struct.unpack_from('<5I', image, phoff + entsize * i)
            if kind == 1 and va <= address < va + size:
                return start + address - va
        raise ValueError(f'No file data at {address:#x}')

    def label(name, address, size):
        pos = offset(address)
        raw = image[pos:pos + size]
        print(f'{name}: .byte ' + ','.join(str(byte) for byte in raw))

    def refs(base, uses, names):
        return [(base + i * 4, name, use) for i, (use, name) in enumerate(zip(uses, names, strict=True))]

    print('.section .rodata\n.balign 8')
    for n in range(4):
        label(f'boot_route_{n}', 0x2456a30 + n * 16, 16)
    label('boot_chance_arg', 0x24b9fc0, 16)
    label('boot_background_arg', 0x24b9fd0, 16)
    label('boot_false', 0x236a660, 16)
    for name, addr in [('startup_name', 0x7d279e), ('boot_create_name', 0x82a00e),
                       ('chance_name', 0x776316)]:
        pos = offset(addr)
        label(name, addr, image.index(0, pos) - pos + 1)
    for name, addr in [('boot_genesis_text', 0x8d26e8), ('boot_background_text', 0x8d26f0),
                       ('boot_utility_text', 0x8d2757), ('boot_action_text', 0x8d275f),
                       ('save_prefix_text', 0x8c8a36), ('save_suffix_text', 0x8c8a3b)]:
        pos = offset(addr)
        print(f'.global {name}')
        label(name, addr, image.index(0, pos) - pos + 1)

    print('.data\n.balign 4\nboot_global_cell: .word boot_global')
    for name in ('route_0', 'route_1', 'route_2', 'route_3', 'false', 'chance_arg', 'background_arg'):
        print(f'boot_{name}_cell: .word boot_{name}')
    for name in ('rng_seed', 'rng_index', 'rng_words', 'genesis_value', 'background_value', 'undefined'):
        print(f'boot_{name}_cell: .word boot_{name}')
    path = Path(__file__).with_name('boot_ids.h')
    for name, number in re.findall(r'X\(([a-z_]+), (\d+)\)', path.read_text()):
        print(f'boot_{name}_cell: .word boot_{name}_id\nboot_{name}_id: .word 0, {number}')

    print('.text')
    calls = dict.fromkeys((0x1568eb8, 0x1568f30, 0x1568fa8), 'boot_truth')
    calls.update(dict.fromkeys((0x1568ef0, 0x1568f68, 0x1568fe0, 0x1569040), 'yyc_assign'))
    calls.update(dict.fromkeys((0x1568f1c, 0x1568f94, 0x156900c, 0x156906c), 'boot_legacy_call'))
    calls.update(dict.fromkeys((0x1569094, 0x15690bc, 0x15690dc), 'yyc_release'))
    event('startup_room_create', 0x1568da4, 0x3f8, calls,
          refs(0x1569154, [0x1568dc4, 0x1568dc8, 0x1568dd4, 0x1568de0, 0x1568df0,
                          0x1568e28, 0x1568e48, 0x1568e68, 0x1568e88, 0x1568eec,
                          0x1568ef8, 0x1568f64, 0x1568f70, 0x1568fdc, 0x1568fe8,
                          0x156903c, 0x1569048, 0x15690ec],
               ['startup_name', 'boot_global_cell', 'trace_cell', 'guard_cell', 'owner_cell',
                'boot_unlock_knuckles_cell', 'boot_unlock_fang_cell', 'boot_unlock_metal_cell',
                'boot_room_type_cell', 'boot_route_0_cell', 'boot_room_goto_cell', 'boot_route_1_cell',
                'boot_room_goto_cell', 'boot_route_2_cell', 'boot_room_goto_cell', 'boot_route_3_cell',
                'boot_room_goto_cell', 'guard_cell']))

    calls = dict.fromkeys((0x1f9d1d4, 0x1f9d204, 0x1f9d25c, 0x1f9d2f4, 0x1f9d354,
                           0x1f9d374, 0x1f9d400, 0x1f9d47c, 0x1f9d508, 0x1f9d538,
                           0x1f9d5cc, 0x1f9d644, 0x1f9d6c8, 0x1f9d73c, 0x1f9d7ac,
                           0x1f9d7c4, 0x1f9d7e4, 0x1f9d7fc, 0x1f9d81c, 0x1f9d834,
                           0x1f9d854, 0x1f9d86c, 0x1f9d88c, 0x1f9d8a4), 'yyc_release')
    calls.update(dict.fromkeys((0x1f9d2d0, 0x1f9d334, 0x1f9d39c, 0x1f9d3d8, 0x1f9d42c,
                                0x1f9d5f4, 0x1f9d668, 0x1f9d6a0, 0x1f9d714, 0x1f9d764), 'yyc_assign'))
    calls.update(dict.fromkeys((0x1f9d234, 0x1f9d290, 0x1f9d4a8, 0x1f9d56c), 'boot_set_builtin'))
    calls.update(dict.fromkeys((0x1f9d3c8, 0x1f9d454, 0x1f9d690, 0x1f9d704, 0x1f9d78c), 'boot_legacy_call'))
    calls.update({0x1f9d4e4: 'boot_compare', 0x1f9d5a4: 'boot_set_object',
                  0x1f9d610: 'boot_script_chance', 0x1f9d614: 'boot_truth'})
    event('boot_object_create', 0x1f9d0bc, 0x96c, calls,
          refs(0x1f9d9bc, [0x1f9d0e4, 0x1f9d0e8, 0x1f9d0f4, 0x1f9d100, 0x1f9d14c,
                          0x1f9d164, 0x1f9d198, 0x1f9d218, 0x1f9d270, 0x1f9d29c, 0x1f9d300,
                          0x1f9d388, 0x1f9d3a4, 0x1f9d428, 0x1f9d434, 0x1f9d488, 0x1f9d4b0,
                          0x1f9d54c, 0x1f9d574, 0x1f9d5f0, 0x1f9d658, 0x1f9d6d8,
                          0x1f9d760, 0x1f9d76c, 0x1f9d8b0, 0x1f9d8bc, 0x1f9d9ac],
               ['boot_create_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_global_cell',
                'boot_language_cell', 'boot_timer_cell', 'boot_y_cell', 'boot_alarm_cell',
                'boot_move_cell', 'boot_done_cell', 'boot_genesis_value', 'boot_layer_get_id_cell',
                'boot_false_cell', 'boot_layer_set_visible_cell', 'boot_image_speed_cell', 'epsilon_cell',
                'boot_image_index_cell', 'boot_state_cell', 'boot_chance_arg_cell', 'boot_background_value',
                'boot_layer_background_get_id_cell', 'boot_background_arg_cell',
                'boot_layer_background_sprite_cell', 'trace_cell', 'guard_cell', 'trace_cell']))

    calls = {0x11c0f84: 'boot_get_static', 0x11c0f9c: 'boot_irandom', 0x11c0fec: 'boot_compare',
             0x11c1024: 'yyc_assign', 0x11c1070: 'yyc_assign'}
    calls.update(dict.fromkeys((0x11c1044, 0x11c1090, 0x11c10b0), 'yyc_release'))
    event('boot_script_chance', 0x11c0ef8, 0x240, calls,
          refs(0x11c111c, [0x11c0f1c, 0x11c0f20, 0x11c0f2c, 0x11c0f38, 0x11c0f7c,
                          0x11c0fcc, 0x11c0fd4],
               ['chance_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_chance_cell',
                'boot_undefined_cell', 'epsilon_cell']))

    event('boot_seed_random', 0xba3094, 0x124, {},
          refs(0xba31ac, [0xba30dc, 0xba30f0, 0xba3100],
               ['boot_rng_seed_cell', 'boot_rng_index_cell', 'boot_rng_words_cell']))
    event('boot_next_random', 0xba3314, 0xa4, {},
          refs(0xba33b0, [0xba3324, 0xba3340], ['boot_rng_index_cell', 'boot_rng_words_cell']))

    print('.section .rodata')
    label('save_name_label', 0x7bba58, len('gml_Script_save_file_name') + 1)
    print('.data\n.balign 4\nsave_string_id: .word 0,1\nsave_string_cell: .word save_string_id')
    print('save_static_id: .word 0,2\nsave_static_cell: .word save_static_id')
    print('.text')
    calls = dict.fromkeys((0x123572c, 0x12358b4, 0x1235940), 'yyc_assign')
    calls.update(dict.fromkeys((0x123577c, 0x12357e8, 0x1235840, 0x1235888), 'yyc_retain_copy'))
    calls.update(dict.fromkeys((0x1235808, 0x12358a8), 'yyc_concat'))
    calls.update(dict.fromkeys((0x12358d4, 0x12358ec, 0x123590c, 0x123591c, 0x1235960,
                                0x1235978, 0x1235998, 0x12359b0), 'yyc_release'))
    calls.update({0x12356ec: 'save_static', 0x12357c4: 'save_to_string', 0x123592c: 'save_debug_name'})
    event('save_file_name', 0x123563c, 0x49c, calls,
          refs(0x1235a98, [0x123566c, 0x1235670, 0x123567c, 0x1235688, 0x12356e4, 0x123571c,
                          0x1235740, 0x1235774, 0x123578c, 0x12357a4, 0x1235810, 0x1235838,
                          0x1235850, 0x12359bc, 0x12359c8, 0x1235a88],
               ['save_name_label', 'trace_cell', 'guard_cell', 'owner_cell', 'save_static_cell',
                'boot_undefined_cell', 'save_prefix', 'save_prefix', 'boot_undefined_cell',
                'save_string_cell', 'save_suffix', 'save_suffix', 'boot_undefined_cell',
                'trace_cell', 'guard_cell', 'trace_cell']))

    def bind_calls(start, end, targets):
        # The input hash pins the original layout. Unknown calls are still
        # redirected to unexpected_call by the emitter.
        calls = {}
        for pc in range(start, end, 4):
            word, = struct.unpack_from('<I', image, pc)
            if word >> 24 != 0xeb:
                continue
            immediate = word & 0xffffff
            if immediate & 0x800000:
                immediate -= 0x1000000
            name = targets.get(pc + 8 + 4 * immediate)
            if name is not None:
                calls[pc] = name
        return calls

    print('.section .rodata\n.balign 8')
    for n in range(3):
        label(f'boot_alarm_arg{n}', 0x24ba010 + n * 16, 16)
    label('boot_true', 0x236a650, 16)
    label('boot_alarm_name', 0x7e2473, len('gml_Object_objBootUp_Alarm_0') + 1)
    label('boot_step_name', 0x7f755d, len('gml_Object_objBootUp_Step_0') + 1)
    print('.data\n.balign 4')
    for name in ('true', 'alarm_arg0', 'alarm_arg1', 'alarm_arg2'):
        print(f'boot_{name}_cell: .word boot_{name}')
    print('.text')
    common = {0x22cde80: 'yyc_release', 0x22cde70: 'yyc_assign', 0x22cdfd0: 'yyc_assign',
              0x22cdfe0: 'boot_legacy_call', 0x22ce050: 'boot_set_builtin',
              0x22ce040: 'boot_compare', 0x22ce200: 'boot_truth',
              0x22ce1e0: 'boot_audio_request'}
    event('boot_object_alarm', 0x1f9db4c, 0x628,
          bind_calls(0x1f9db4c, 0x1f9e11c, common),
          refs(0x1f9e11c, [0x1f9db6c, 0x1f9db70, 0x1f9db7c, 0x1f9db88, 0x1f9dbdc, 0x1f9dbf4,
                          0x1f9dc14, 0x1f9dc40, 0x1f9dcac, 0x1f9dd38, 0x1f9dd44, 0x1f9dda0,
                          0x1f9de30, 0x1f9de3c, 0x1f9dea8, 0x1f9ded0, 0x1f9dee8, 0x1f9df10,
                          0x1f9df4c, 0x1f9e060, 0x1f9e06c, 0x1f9e10c],
               ['boot_alarm_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_global_cell',
                'boot_sfx_volume_cell', 'boot_background_value', 'boot_layer_get_id_cell',
                'boot_layer_background_get_id_cell', 'boot_alarm_arg0_cell',
                'boot_layer_background_index_cell', 'boot_genesis_value', 'boot_true_cell',
                'boot_layer_set_visible_cell', 'boot_alarm_arg1_cell', 'boot_alarm_arg2_cell',
                'boot_alarm_arg0_cell', 'boot_done_cell', 'boot_alarm_cell',
                'trace_cell', 'guard_cell', 'trace_cell']))

    # Step has further branches that are unreachable during the initial idle
    # phase. Keep their static references valid, with unsupported calls
    # stopping execution at the bridge.
    # Constants are the original export RValues, addressed via loader GOT cells.
    print('.section .rodata\n.balign 8')
    for n in range(1, 6):
        label(f'boot_step_arg{n}', 0x24ba420 + n * 16, 16)
    print('.data\n.balign 4')
    for n in range(1, 6):
        print(f'boot_step_arg{n}_cell: .word boot_step_arg{n}')
    print('.text')
    step = {0x22ce1c0: 'boot_add_int', 0x22cdfc0: 'boot_get_builtin',
            0x22ce220: 'boot_read_undefined', 0x22ed990: 'boot_input_check'}
    event('boot_object_step', 0x1fa1928, 0xa18,
          bind_calls(0x1fa1928, 0x1fa22c0, common | step),
          refs(0x1fa22c0, [0x1fa1950, 0x1fa1954, 0x1fa1960, 0x1fa196c, 0x1fa19b8, 0x1fa19d0,
                          0x1fa19fc, 0x1fa1a2c, 0x1fa1a5c, 0x1fa1ae8, 0x1fa1b38, 0x1fa1b50,
                          0x1fa1ba0, 0x1fa1bcc, 0x1fa1bfc, 0x1fa1ca8, 0x1fa1cd4, 0x1fa1cec,
                          0x1fa1d68, 0x1fa1de0, 0x1fa1e70, 0x1fa1e88, 0x1fa1e94, 0x1fa1eec,
                          0x1fa1f1c, 0x1fa1f74, 0x1fa1f8c, 0x1fa1fec, 0x1fa207c,
                          0x1fa21b0, 0x1fa21bc, 0x1fa22b0],
               ['boot_step_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_global_cell',
                'boot_sfx_volume_cell', 'boot_timer_cell', 'boot_y_cell', 'epsilon_cell',
                'boot_vspeed_cell', 'boot_undefined_cell', 'boot_step_arg1_cell', 'boot_move_cell',
                'boot_vspeed_cell', 'epsilon_cell', 'boot_step_arg2_cell', 'boot_step_arg3_cell',
                'boot_step_arg3_cell', 'boot_y_cell', 'boot_step_arg4_cell', 'boot_utility_value',
                'boot_step_arg5_cell', 'boot_instance_create_layer_cell', 'boot_undefined_builtin_cell',
                'boot_action_value', 'boot_timer_cell', 'epsilon_cell', 'boot_done_cell', 'boot_alarm_cell',
                'trace_cell', 'guard_cell', 'trace_cell']))

    print('.section .rodata\n.balign 8')
    label('boot_alarm1_sound', 0x24ba070, 16)
    label('boot_alarm1_value', 0x24ba080, 16)
    label('boot_alarm1_name', 0x786b2b, len('gml_Object_objBootUp_Alarm_1') + 1)
    print('.data\n.balign 4\nboot_alarm1_sound_cell: .word boot_alarm1_sound')
    print('boot_alarm1_value_cell: .word boot_alarm1_value\n.text')
    event('boot_object_alarm1', 0x1f9e298, 0x35c,
          bind_calls(0x1f9e298, 0x1f9e5c4, common),
          refs(0x1f9e5c4, [0x1f9e2bc, 0x1f9e2c0, 0x1f9e2cc, 0x1f9e2d8, 0x1f9e320, 0x1f9e338,
                          0x1f9e350, 0x1f9e3c4, 0x1f9e418, 0x1f9e444, 0x1f9e45c, 0x1f9e538],
               ['boot_alarm1_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_global_cell',
                'boot_sfx_volume_cell', 'boot_move_cell', 'boot_vspeed_cell',
                'boot_alarm1_sound_cell', 'boot_alarm1_value_cell', 'boot_alarm1_value_cell', 'guard_cell']))

    print('.section .rodata\n.balign 8')
    label('boot_alarm8_name', 0x846032, len('gml_Object_objBootUp_Alarm_8') + 1)
    label('boot_alarm8_default_sound', 0x24ba3a0, 16)
    label('boot_alarm8_loop', 0x24ba3b0, 16)
    print('.data\n.balign 4\nboot_alarm8_default_sound_cell: .word boot_alarm8_default_sound')
    print('boot_alarm8_loop_cell: .word boot_alarm8_loop\n.text')
    event('boot_object_alarm8', 0x1fa1000, 0x480,
          bind_calls(0x1fa1000, 0x1fa1444, common | {
              0x22ce220: 'boot_read_undefined', 0x22ed6c0: 'boot_fade_request'}),
          refs(0x1fa1444, [0x1fa1024, 0x1fa1028, 0x1fa1034, 0x1fa1040, 0x1fa1088,
                          0x1fa10a0, 0x1fa10c4, 0x1fa1184, 0x1fa11bc, 0x1fa1258,
                          0x1fa1280, 0x1fa1298, 0x1fa138c, 0x1fa1398, 0x1fa1434],
               ['boot_alarm8_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_global_cell',
                'boot_sfx_volume_cell', 'boot_done_cell', 'boot_room_cell', 'boot_room_next_cell',
                'boot_alarm8_default_sound_cell', 'boot_alarm8_loop_cell', 'boot_true_cell',
                'trace_cell', 'guard_cell', 'trace_cell']))

    print('.section .rodata')
    label('title_menu_alarm_name', 0x7efe08, len('gml_Object_objTSmenu_Alarm_0') + 1)
    print('.text')
    event('title_menu_alarm0', 0x1fc4380, 0x1e8,
          bind_calls(0x1fc4380, 0x1fc4550, common | {0x22ce030: 'boot_instance_exists'}),
          refs(0x1fc4550, [0x1fc439c, 0x1fc43a4, 0x1fc43b0, 0x1fc43bc, 0x1fc441c, 0x1fc44a0],
               ['title_menu_alarm_name', 'trace_cell', 'guard_cell', 'owner_cell',
                'boot_alarm_cell', 'boot_visible_cell']))

    print('.section .rodata')
    label('prologue_step_name', 0x837fc8, len('gml_Object_objPrologueText_Step_0') + 1)
    print('.text')
    event('prologue_step', 0x2035c98, 0x1fc,
          bind_calls(0x2035c98, 0x2035e7c, common | {
              0x22ce220: 'boot_read_undefined', 0x22ed990: 'boot_input_check',
              0x22edcb0: 'boot_goto_next'}),
          refs(0x2035e7c, [0x2035cb8, 0x2035cbc, 0x2035cc8, 0x2035cd4, 0x2035d20, 0x2035d4c],
               ['prologue_step_name', 'trace_cell', 'guard_cell', 'owner_cell',
                'boot_undefined_builtin_cell', 'boot_action_value']))

    print('.section .rodata')
    label('title_menu_draw_name', 0x7a93ef, len('gml_Object_objTSmenu_Draw_0') + 1)
    print('.text')
    event('title_menu_draw', 0x1fc5b54, 0x94,
          {0x1fc5ba8: 'boot_draw_self'},
          refs(0x1fc5bd8, [0x1fc5b6c, 0x1fc5b70, 0x1fc5b7c, 0x1fc5b88],
               ['title_menu_draw_name', 'trace_cell', 'guard_cell', 'owner_cell']))

    print('.section .rodata')
    label('fade_create_name', 0x83ebec, len('gml_Object_objFadeRoom_Create_0') + 1)
    label('fade_parent_create_name', 0x81a90e, len('gml_Object_parFade_Create_0') + 1)
    print('.text')
    event('fade_object_create', 0x1f4582c, 0x364,
          bind_calls(0x1f4582c, 0x1f45b64, common | {0x22edd30: 'fade_parent_create'}),
          refs(0x1f45b64, [0x1f45848, 0x1f45850, 0x1f4585c, 0x1f45868, 0x1f458a8, 0x1f45904,
                          0x1f45958, 0x1f459ac, 0x1f45a1c, 0x1f45a3c, 0x1f45a9c],
               ['fade_create_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_red_cell',
                'boot_green_cell', 'boot_blue_cell', 'boot_fps_cell', 'boot_alarm_cell',
                'boot_room_target_cell', 'boot_delay_cell']))
    event('fade_parent_create', 0x1f21b7c, 0x190,
          bind_calls(0x1f21b7c, 0x1f21cf8, common | {
              0x22ce0c0: 'boot_get_object', 0x22ce0d0: 'boot_subtract_int'}),
          refs(0x1f21cf8, [0x1f21b98, 0x1f21b9c, 0x1f21ba8, 0x1f21bb4, 0x1f21bc0],
               ['fade_parent_create_name', 'boot_depth_cell', 'trace_cell', 'guard_cell', 'owner_cell']))

    print('.section .rodata')
    label('fade_step_name', 0x778bc7, len('gml_Object_objFadeRoom_Step_0') + 1)
    label('fade_alarm0_name', 0x81357b, len('gml_Object_objFadeRoom_Alarm_0') + 1)
    label('fade_alarm1_name', 0x7d4599, len('gml_Object_objFadeRoom_Alarm_1') + 1)
    label('fade_destroy_name', 0x7a266a, len('gml_Object_objFadeRoom_Destroy_0') + 1)
    print('.text')
    event('fade_step', 0x1f464c8, 0x64c,
          bind_calls(0x1f464c8, 0x1f46ae0, common),
          refs(0x1f46ae0, [0x1f464ec, 0x1f464f4, 0x1f46500, 0x1f4650c, 0x1f46518,
                          0x1f46564, 0x1f466c0, 0x1f46838, 0x1f469c8, 0x1f469f8,
                          0x1f46a38, 0x1f46a44, 0x1f46ac8],
               ['fade_step_name', 'boot_red_cell', 'trace_cell', 'guard_cell', 'owner_cell',
                'epsilon_cell', 'boot_green_cell', 'boot_blue_cell', 'boot_delay_cell',
                'boot_alarm_cell', 'trace_cell', 'guard_cell', 'trace_cell']))
    event('fade_alarm0', 0x1f45e90, 0x4fc,
          bind_calls(0x1f45e90, 0x1f46358, common | {
              0x22ce060: 'boot_destroy_fade', 0x22ce0e0: 'boot_subtract_value'}),
          refs(0x1f46358, [0x1f45eb0, 0x1f45eb8, 0x1f45ec4, 0x1f45ed0, 0x1f45ef4, 0x1f45f18,
                          0x1f45fcc, 0x1f4610c, 0x1f46240, 0x1f46270, 0x1f4629c, 0x1f462b8,
                          0x1f46348],
               ['fade_alarm0_name', 'trace_cell', 'guard_cell', 'owner_cell', 'boot_red_cell',
                'epsilon_cell', 'boot_green_cell', 'boot_blue_cell', 'boot_fps_cell',
                'boot_alarm_cell', 'guard_cell', 'trace_cell', 'trace_cell']))
    event('fade_alarm1', 0x1f4642c, 0x9c, {0x1f46488: 'boot_destroy_fade'},
          refs(0x1f464b8, [0x1f46448, 0x1f4644c, 0x1f46458, 0x1f46464],
               ['fade_alarm1_name', 'trace_cell', 'guard_cell', 'owner_cell']))
    event('fade_destroy', 0x1f45c30, 0x1c0,
          bind_calls(0x1f45c30, 0x1f45dd4, common | {0x22ce070: 'boot_not_equal_int'}),
          refs(0x1f45dd4, [0x1f45c50, 0x1f45c54, 0x1f45c60, 0x1f45c6c,
                          0x1f45c7c, 0x1f45d20, 0x1f45d8c],
               ['fade_destroy_name', 'boot_room_target_cell', 'trace_cell', 'guard_cell',
                'owner_cell', 'boot_room_goto_cell', 'guard_cell']))

    print('.section .rodata')
    label('presents_name', 0x7d9504, len('gml_Room_rmPresents_Create') + 1)
    label('presents2_name', 0x77e039, len('gml_Room_rmPresents2_Create') + 1)
    print('.text')
    presentation_calls = common | {0x22ce1a0: 'boot_set_object', 0x22ed050: 'boot_resize_view'}
    event('presents_create', 0x1569bc4, 0x258,
          bind_calls(0x1569bc4, 0x1569df0, presentation_calls),
          refs(0x1569df0, [0x1569be8, 0x1569bec, 0x1569bf8, 0x1569c04, 0x1569c14,
                          0x1569c3c, 0x1569c5c, 0x1569cb8, 0x1569d88, 0x1569d94, 0x1569de0],
               ['presents_name', 'boot_global_cell', 'trace_cell', 'guard_cell', 'owner_cell',
                'boot_room_type_cell', 'boot_score_cell', 'boot_state_cell',
                'trace_cell', 'guard_cell', 'trace_cell']))
    event('presents2_create', 0x156a208, 0x1e0,
          bind_calls(0x156a208, 0x156a3cc, presentation_calls),
          refs(0x156a3cc, [0x156a22c, 0x156a230, 0x156a23c, 0x156a248, 0x156a258,
                          0x156a280, 0x156a2e0],
               ['presents2_name', 'boot_global_cell', 'trace_cell', 'guard_cell', 'owner_cell',
                'boot_room_type_cell', 'boot_state_cell']))

    # Title scripts use non-contiguous literal pools interleaved with code.
    print('.section .rodata')
    label('title_increment', 0x77c05f, 3)
    print('.global title_text')
    label('title_text', 0x8d27f2, 0x28)
    menu_args = (
        0x2456c20, 0x24bb4f0, 0x24bb500, 0x24bb510, 0x24bb520, 0x24bb530,
        0x244b2e0, 0x24518b0, 0x24518c0, 0x24518d0, 0x24bbfe0, 0x24bbff0,
        0x24bc000, 0x24bc010, 0x24bc020, 0x24bc030, 0x236a660, 0x24519b0,
        0x24519c0, 0x24517a0, 0x24517b0, 0x24517c0, 0x24517d0,
        0x2451a60, 0x2451a70, 0x2451a80, 0x2451ac0, 0x24570e0,
    )
    for i, addr in enumerate(menu_args):
        print('.balign 8')
        label(f'menu_arg_{i}', addr, 16)
        print(f'menu_arg_{i}_cell: .word menu_arg_{i}')
    # Original zero constants reside in the runner's BSS.
    print('.balign 8\ntitle_zero: .zero 16\ntitle_zero_cell: .word title_zero')
    title_calls = presentation_calls | step | {
        0x22ce190: 'title_set_music', 0x22ce2d0: 'title_unload_audio',
        0x22ce0d0: 'boot_subtract_int', 0x22ce240: 'title_multiply',
        0x22ce250: 'scalar_plus', 0x22ce260: 'scalar_mul',
        0x22ce0e0: 'boot_subtract_value', 0x22ce3d0: 'title_divide',
        0x22ce080: 'as_real', 0x22ce100: 'title_index', 0x22cd57c: 'to_index',
        0x22cdff0: 'title_push', 0x22ce000: 'title_pop',
        0x22ec4f0: 'title_element', 0x22ec430: 'title_element',
        0x22ed900: 'title_font', 0x22ecbe0: 'title_font_fix',
        0x22ec730: 'title_zig', 0x22ce010: 'title_set_transition',
        0x1fc413c: 'yyc_retain_copy', 0x1fc5a30: 'yyc_retain_copy',
    }

    title_calls.update({
        0x22ce0c0: 'boot_get_object', 0x22ec3e0: 'boot_get_static',
        0x22ce070: 'boot_not_equal_int', 0x22ed300: 'menu_translate',
        0x13e2484: 'yyc_retain_copy', 0x22ed050: 'boot_resize_view',
        0x13dec38: 'yyc_retain_copy', 0x1fe5be0: 'yyc_retain_copy',
        0x1fe74d8: 'yyc_retain_copy', 0x1fea6e0: 'yyc_retain_copy',
        0x11b1790: 'yyc_retain_copy', 0x1fec5b8: 'yyc_retain_copy',
        0x22edd50: 'menu_sine', 0x22ce1b0: 'menu_event_user',
        0x22ed950: 'menu_exit', 0x22ed520: 'menu_sprite',
        0x22ed910: 'menu_align', 0x22dc240: 'menu_colour',
        0x22ee910: 'menu_nine', 0x22edf00: 'menu_extended',
        0x22ed580: 'menu_text', 0x22ee940: 'draw_option',
        0x22ed940: 'menu_item', 0x22ed920: 'menu_sprite_ext',
        0x22ec710: 'menu_palette', 0x22ec720: 'menu_palette_reset',
        0x22ecc10: 'title_font_fix', 0x13dbe1c: 'yyc_retain_copy',
        0x22ec640: 'menu_min', 0x22ce060: 'menu_destroy', 0x13e03f0: 'yyc_retain_copy',
    })
    print('.section .rodata\n.global menu_keys, menu_controls')
    label('menu_keys', 0x8cb067, 296)
    label('menu_controls', 0x8d2a51, 42)
    label('title_room_create_name', 0x7c3864, image.index(0, 0x7c3864) - 0x7c3864 + 1)
    label('title_circle_name', 0x776dfd, image.index(0, 0x776dfd) - 0x776dfd + 1)
    label('title_tails_name', 0x7b543c, image.index(0, 0x7b543c) - 0x7b543c + 1)
    label('title_create_name', 0x7c58fc, image.index(0, 0x7c58fc) - 0x7c58fc + 1)
    label('title_step_name', 0x7a286a, image.index(0, 0x7a286a) - 0x7a286a + 1)
    label('title_zig_name', 0x7ed68e, image.index(0, 0x7ed68e) - 0x7ed68e + 1)
    label('main_room_name', 0x7fc836, image.index(0, 0x7fc836) - 0x7fc836 + 1)
    label('main_placement_name', 0x7edebd, image.index(0, 0x7edebd) - 0x7edebd + 1)
    label('main_init_name', 0x7d846c, image.index(0, 0x7d846c) - 0x7d846c + 1)
    label('main_confirm_name', 0x7acd7b, image.index(0, 0x7acd7b) - 0x7acd7b + 1)
    label('menu_create_name', 0x7b015b, image.index(0, 0x7b015b) - 0x7b015b + 1)
    label('menu_alarm0_name', 0x79bfaf, image.index(0, 0x79bfaf) - 0x79bfaf + 1)
    label('menu_alarm1_name', 0x7b017d, image.index(0, 0x7b017d) - 0x7b017d + 1)
    label('menu_alarm2_name', 0x7e8e55, image.index(0, 0x7e8e55) - 0x7e8e55 + 1)
    label('menu_alarm3_name', 0x82a069, image.index(0, 0x82a069) - 0x82a069 + 1)
    label('menu_user_name', 0x7f7646, image.index(0, 0x7f7646) - 0x7f7646 + 1)
    label('menu_step_name', 0x81ab5d, image.index(0, 0x81ab5d) - 0x81ab5d + 1)
    label('menu_sine_name', 0x7f4bcd, image.index(0, 0x7f4bcd) - 0x7f4bcd + 1)
    label('menu_draw_name', 0x8460b1, image.index(0, 0x8460b1) - 0x8460b1 + 1)

    label('game_init_name', 0x7bae11, 33)
    label('game_confirm_name', 0x8024f6, 36)
    label('game_return_name', 0x78a9b3, 35)
    label('draw_option_name', 0x7f4e7c, 30)
    cells = {
        0x7f4e7c: 'draw_option_name', 0x23561ec: 'boot_draw_option_cell',
        0x2349dd8: 'boot_floor_cell',
        0x23561f8: 'menu_arg_19_cell', 0x23561fc: 'menu_arg_20_cell',
        0x2356200: 'menu_arg_21_cell', 0x2356208: 'menu_arg_22_cell',
        0x7bae11: 'game_init_name', 0x8024f6: 'game_confirm_name', 0x78a9b3: 'game_return_name',
        0x2356268: 'boot_menu_main_game_init_cell',
        0x23503d8: 'boot_string_lower_cell',
        0x235626c: 'boot_game_confirm_cell', 0x235628c: 'boot_game_confirm_cell',
        0x2356274: 'boot_game_return_cell', 0x23562a0: 'boot_game_return_cell',
        0x2356290: 'menu_arg_17_cell', 0x2356294: 'menu_arg_18_cell',
        0x2738700: 'menu_strings + 176', 0x2738710: 'menu_strings + 192',
        0x2738720: 'menu_strings + 208', 0x2738730: 'menu_strings + 224',
        0x776dfd: 'title_circle_name',
        0x77c05f: 'title_increment',
        0x79bfaf: 'menu_alarm0_name',
        0x7a286a: 'title_step_name',
        0x7acd7b: 'main_confirm_name',
        0x7b015b: 'menu_create_name',
        0x7b017d: 'menu_alarm1_name',
        0x7b543c: 'title_tails_name',
        0x7c3864: 'title_room_create_name',
        0x7c58fc: 'title_create_name',
        0x7d846c: 'main_init_name',
        0x7e8e55: 'menu_alarm2_name',
        0x7ed68e: 'title_zig_name',
        0x7edebd: 'main_placement_name',
        0x7f4bcd: 'menu_sine_name',
        0x7f7646: 'menu_user_name',
        0x7fc836: 'main_room_name',
        0x81ab5d: 'menu_step_name',
        0x82a069: 'menu_alarm3_name',
        0x8460b1: 'menu_draw_name',
        0x234983c: 'boot_global_cell',
        0x2349840: 'trace_cell',
        0x2349844: 'guard_cell',
        0x2349848: 'owner_cell',
        0x2349860: 'boot_f_cell',
        0x2349864: 'boot_x_cell',
        0x2349868: 'boot_y_cell',
        0x2349874: 'boot_room_target_cell',
        0x234988c: 'epsilon_cell',
        0x23498c8: 'boot_depth_cell',
        0x23498d0: 'boot_instance_create_depth_cell',
        0x23498e4: 'boot_visible_cell',
        0x23498e8: 'boot_state_cell',
        0x23498f8: 'boot_audio_sound_gain_cell',
        0x2349908: 'boot_audio_group_load_cell',
        0x2349928: 'boot_image_speed_cell',
        0x2349938: 'boot_sfx_volume_cell',
        0x234998c: 'boot_room_height_cell',
        0x2349994: 'boot_view_camera_cell',
        0x2349998: 'boot_camera_get_view_x_cell',
        0x234999c: 'boot_camera_get_view_width_cell',
        0x23499dc: 'menu_arg_16_cell',
        0x2349a5c: 'boot_alarm_cell',
        0x2349cf0: 'boot_phase_cell',
        0x2349d08: 'boot_view_width_cell',
        0x2349de0: 'boot_grav_cell',
        0x234ad88: 'boot_undefined_cell',
        0x234e5d4: 'boot_undefined_builtin_cell',
        0x234e6e8: 'boot_array_length_cell',
        0x234ed2c: 'boot_draw_get_font_cell',
        0x234f234: 'boot_menu_x_cell',
        0x234f23c: 'boot_options_id_cell',
        0x234f258: 'boot_free_play_cell',
        0x234f308: 'boot_language_cell',
        0x234f424: 'boot_os_cell',
        0x235056c: 'boot_font_advance_s_cell',
        0x2350570: 'boot_font_small_cell',
        0x2350574: 'boot_font_plaza_s_cell',
        0x2350590: 'boot_language_option_cell',
        0x2350594: 'boot_language_flag_cell',
        0x2350728: 'boot_lerp_cell',
        0x2351194: 'boot_script_execute_cell',
        0x235135c: 'boot_dsin_cell',
        0x23519fc: 'boot_sprite_get_height_cell',
        0x2351e44: 'boot_score_cell',
        0x2351eac: 'boot_room_type_cell',
        0x2352a78: 'boot_options_cell',
        0x2352acc: 'boot_ban_string_cell',
        0x2352ad0: 'boot_options_available_cell',
        0x2352ad4: 'boot_dbox_width_cell',
        0x2352ad8: 'boot_dbox_tile_cell',
        0x2352adc: 'boot_dbox_w_cell',
        0x2352ae0: 'boot_dbox_h_cell',
        0x2352ae4: 'boot_confirm_script_cell',
        0x2352aec: 'boot_next_menu_cell',
        0x2352af0: 'boot_menu_main_game_init_cell',
        0x2352af4: 'boot_return_script_cell',
        0x2353810: 'boot_ystart_cell',
        0x2353c1c: 'boot_letters_cell',
        0x23540b0: 'boot_sin_oscillate_cell',
        0x2354118: 'boot_zig_to_room_cell',
        0x235411c: 'menu_arg_6_cell',
        0x235573c: 'boot_fps_cell',
        0x23561ac: 'boot_string_width_cell',
        0x23561f0: 'boot_move_x_cell',
        0x23561f4: 'boot_pal_timer_cell',
        0x2356204: 'boot_sine_y_cell',
        0x2356230: 'boot_menu_main_menu_init_cell',
        0x2356234: 'boot_menu_main_menu_confirm_cell',
        0x2356240: 'boot_menu_main_menu_confirm_cell',
        0x2356244: 'menu_arg_7_cell',
        0x2356248: 'menu_arg_8_cell',
        0x235624c: 'menu_arg_9_cell',
        0x2356270: 'boot_menu_main_menu_init_cell',
        0x23562a4: 'boot_menu_count_up_cell',
        0x23562b4: 'boot_display_description_cell',
        0x23562b8: 'boot_description_cell',
        0x23562bc: 'boot_menu_spacing_cell',
        0x2358568: 'boot_init_script_cell',
        0x2358570: 'boot_menu_delay_cell',
        0x23585cc: 'menu_arg_0_cell',
        0x23585d0: 'title_zero_cell',
        0x2358730: 'boot_yy_cell',
        0x235893c: 'boot_delay_cell',
        0x2359798: 'boot_flash_timer_cell',
        0x2359ba8: 'boot_sine_timer_cell',
        0x2359c5c: 'boot_pause_option_cell',
        0x2359c60: 'boot_pause_option_max_cell',
        0x235ad54: 'boot_sine_speed_cell',
        0x235dc24: 'boot_started_cell',
        0x235dc28: 'boot_usable_cell',
        0x235dc34: 'boot_menu_y_cell',
        0x235dc38: 'boot_title_delay_cell',
        0x235dc50: 'boot_dbox_lerp_speed_cell',
        0x235dc54: 'boot_dbox_text_sep_cell',
        0x235dc58: 'boot_dbox_sprite_cell',
        0x235dc5c: 'boot_dbox_x_cell',
        0x235dc60: 'boot_dbox_y_cell',
        0x235dc64: 'boot_selected_pal_timer_cell',
        0x235dc68: 'boot_pal_speed_cell',
        0x235dc6c: 'boot_sine_x_cell',
        0x235dc70: 'boot_cursor_xgoal_cell',
        0x235dc74: 'boot_cursor_xstart_cell',
        0x235dc78: 'boot_cursor_x_cell',
        0x235dc7c: 'boot_cursor_y_cell',
        0x235dc80: 'boot_cursor_xdist_cell',
        0x235dc84: 'boot_cursor_ydist_cell',
        0x235dc88: 'boot_cursor_sprite_cell',
        0x235dc8c: 'boot_confirm_alarm_cell',
        0x235dc90: 'boot_menu_lerp_speed_cell',
        0x235dc94: 'boot_time_buffer_cell',
        0x235dc98: 'boot_ban_sprite_cell',
        0x235dc9c: 'boot_ban_x_cell',
        0x235dca0: 'boot_ban_y_cell',
        0x235dca4: 'boot_ban_goal_y_cell',
        0x235dca8: 'boot_ban_max_lerp_cell',
        0x235dcac: 'boot_ban_lerp_speed_cell',
        0x235dcb0: 'boot_move_banner_cell',
        0x235f0b0: 'boot_characters_cell',
        0x235f0b4: 'boot_disabled_cell',
        0x235f0b8: 'boot_count_up_cell',
        0x235f0bc: 'boot_y_spd_cell',
        0x235f0c0: 'boot_y_timer_cell',
        0x235f0c4: 'menu_arg_1_cell',
        0x235f0c8: 'menu_arg_2_cell',
        0x235f0cc: 'menu_arg_3_cell',
        0x235f0d0: 'menu_arg_4_cell',
        0x235f0d4: 'title_zero_cell',
        0x235f0d8: 'menu_arg_5_cell',
        0x235f214: 'title_zero_cell',
        0x235f218: 'menu_arg_10_cell',
        0x235f21c: 'menu_arg_11_cell',
        0x235f220: 'menu_arg_12_cell',
        0x235f224: 'menu_arg_13_cell',
        0x235f228: 'menu_arg_14_cell',
        0x235f22c: 'menu_arg_15_cell',
        0x27386b0: 'menu_strings + 96',
        0x27386c0: 'menu_strings + 112',
        0x27386d0: 'menu_strings + 128',
        0x27386e0: 'menu_strings + 144',
        0x27386f0: 'menu_strings + 160',
        0x2745aa8: 'title_strings + 0',
        0x2745ab8: 'title_strings + 16',
        0x2745ac8: 'title_strings + 32',
        0x2745ad8: 'title_strings + 48',
        0x2745ae8: 'title_strings + 64',
        0x2745af8: 'title_strings + 80',
        0x2745b08: 'title_strings + 96',
        0x2745b18: 'title_strings + 112',
        0x2745b28: 'title_strings + 128',
        0x2745b38: 'title_strings + 144',
        0x2746170: 'menu_strings + 0',
        0x2746180: 'menu_strings + 16',
        0x2746190: 'menu_strings + 32',
        0x27461a0: 'menu_strings + 48',
        0x27461b0: 'menu_strings + 64',
        0x27461c0: 'menu_strings + 80',
    }
    # Competition uses the same inherited menu controller and a separate room.
    for name, pos in [('comp_room', 0x7e021d), ('comp_placement', 0x77e055),
                      ('comp_init', 0x78aa0b), ('comp_confirm', 0x7a65d0), ('comp_return', 0x7e5dcb)]:
        label(name + '_name', pos, image.index(0, pos) - pos + 1)
        cells[pos] = name + '_name'
    cells.update({
        0x2358608: 'boot_comp_init_cell',
        0x23562b0: 'boot_comp_init_cell', 0x23562c0: 'boot_comp_confirm_cell',
        0x23562d0: 'boot_comp_confirm_cell', 0x23562c4: 'boot_comp_return_cell',
        0x23562e8: 'boot_comp_return_cell', 0x2351fe8: 'boot_pad_one_cell',
        0x2351fec: 'boot_pad_two_cell', 0x235202c: 'boot_classic_cell',
        0x2352004: 'boot_game_type_cell', 0x23562d4: 'menu_arg_23_cell',
        0x23562d8: 'menu_arg_24_cell', 0x23562dc: 'menu_arg_25_cell',
        0x23562ec: 'menu_arg_26_cell', 0x2358604: 'menu_arg_27_cell',
    })
    for i in range(11):
        cells[0x2738740 + i * 16] = f'menu_strings + {(15+i)*16}'
    # ARM PIC loads fetch an offset from the literal pool, then use PC
    # plus that register to address a GOT cell or a local string.
    def menu_event(name, start, size):
        loads, references = {}, {}
        for pc in range(start, start + size, 4):
            word, = struct.unpack_from('<I', image, pc)
            if word & 0x0fff0000 == 0x059f0000:
                loads[(word >> 12) & 15] = pc + 8 + (word & 4095)
            if word & 0x0fff0ff0 not in (0x079f0000, 0x008f0000):
                continue
            literal = loads.get(word & 15)
            if literal is None or not start <= literal < start + size:
                continue
            delta, = struct.unpack_from('<I', image, literal)
            address = (pc + 8 + delta) & 0xffffffff
            if address not in cells:
                raise ValueError(f'{name} has an unbound reference at {pc:#x} to {address:#x}')
            references[literal] = (literal, cells[address], pc)
        event(name, start, size, bind_calls(start, start + size, title_calls), references.values())

    print('.text')
    menu_event('title_room_create', 0x156a70c, 0x420)
    menu_event('title_circle', 0x156abcc, 0x1e0)
    menu_event('title_logo', 0x156ae4c, 0x18)
    menu_event('title_tails', 0x156ae64, 0x1d8)
    menu_event('title_create', 0x1fc2b90, 0x15ac)
    menu_event('title_step', 0x1fc4608, 0x1428)
    menu_event('title_zig', 0x11b4b24, 0x4ec)
    menu_event('main_room', 0x156cca8, 0x368)
    menu_event('main_placement', 0x156d0b0, 0x178)
    menu_event('main_init', 0x13de088, 0xa68)
    menu_event('main_confirm', 0x13dedec, 0x5d4)
    menu_event('menu_create', 0x1fe41f4, 0x19ec)
    menu_event('menu_alarm0', 0x1fe63a0, 0x1138)
    menu_event('menu_alarm1', 0x1fe7578, 0x1a8)
    menu_event('menu_alarm2', 0x1fe6228, 0xe0)
    menu_event('menu_alarm3', 0x1fe6308, 0x98)
    menu_event('menu_user', 0x1fea894, 0x17c)
    menu_event('menu_step', 0x1fe77c0, 0x2f20)
    menu_event('menu_sine', 0x11b116c, 0x4dc)
    menu_event('menu_draw', 0x1feaab0, 0x1b08)

    menu_event('game_init', 0x13df914, 2452)
    menu_event('game_confirm', 0x13e08e4, 1104)
    menu_event('game_return', 0x13e0f1c, 384)
    menu_event('draw_option', 0x13da314, 6592)

    menu_event('comp_room', 0x156e15c, 1068)
    menu_event('comp_placement', 0x156e628, 376)
    menu_event('comp_init', 0x13e1284, 4280)
    menu_event('comp_confirm', 0x13e2758, 1912)
    menu_event('comp_return', 0x13e30b8, 380)
