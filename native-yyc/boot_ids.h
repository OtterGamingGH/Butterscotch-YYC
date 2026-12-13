#ifndef STT_YYC_BOOT_IDS_H
#define STT_YYC_BOOT_IDS_H

#define BOOT_START_KEYS(X) \
    X(unlock_knuckles, 60) X(unlock_fang, 61) X(unlock_metal, 62) X(room_type, 63) \
    X(language, 64) X(timer, 65) X(y, 66) X(alarm, 67) \
    X(move, 68) X(done, 69) X(image_speed, 70) X(image_index, 71) \
    X(state, 72) X(sfx_volume, 73) X(vspeed, 74) X(undefined_builtin, 75) \
    X(red, 76) X(green, 77) X(blue, 78) X(fps, 79) \
    X(room_goto, 80) X(layer_get_id, 81) X(layer_set_visible, 82) X(layer_background_get_id, 83) \
    X(layer_background_sprite, 84) X(chance, 85) X(layer_background_index, 86) X(instance_create_layer, 87) \
    X(room, 88) X(room_next, 89) X(visible, 90) X(depth, 91) \
    X(room_target, 92) X(delay, 93) X(score, 94) X(view_width, 95) \
    X(x, 96) X(ystart, 97) X(font_small, 98) X(letters, 99) \
    X(characters, 100) X(pause_option, 101) X(pause_max, 102) X(disabled, 103) \
    X(sine_speed, 104) X(count_up, 105) X(time_buffer, 106) X(yy, 107) \
    X(y_spd, 108) X(y_timer, 109) X(grav, 110) X(string_width, 111) \
    X(f, 112) X(audio_gain, 113) X(pause_option_max, 114) X(audio_sound_gain, 115) \
    X(zig_to_room, 116) X(instance_create_depth, 117) X(free_play, 118) X(init_script, 119) \
    X(menu_main_menu_init, 120) X(menu_delay, 121) X(os, 122) X(ban_string, 123) \
    X(options, 124) X(options_available, 125) X(array_length, 126) X(dbox_width, 127) \
    X(dbox_tile, 128) X(dbox_w, 129) X(dbox_h, 130) X(confirm_script, 131) \
    X(menu_main_menu_confirm, 132) X(next_menu, 133) X(menu_main_game_init, 134) X(return_script, 135) \
    X(options_id, 136) X(phase, 137) X(audio_group_load, 138) X(started, 139) \
    X(usable, 140) X(menu_x, 141) X(menu_y, 142) X(menu_spacing, 143) \
    X(title_delay, 144) X(display_description, 145) X(dbox_lerp_speed, 146) X(dbox_text_sep, 147) \
    X(dbox_sprite, 148) X(dbox_x, 149) X(dbox_y, 150) X(room_height, 151) \
    X(selected_pal_timer, 152) X(pal_timer, 153) X(pal_speed, 154) X(flash_timer, 155) \
    X(language_option, 156) X(language_flag, 157) X(sine_x, 158) X(sine_y, 159) \
    X(cursor_xgoal, 160) X(cursor_xstart, 161) X(cursor_x, 162) X(cursor_y, 163) \
    X(cursor_xdist, 164) X(cursor_ydist, 165) X(cursor_sprite, 166) X(sine_timer, 167) \
    X(confirm_alarm, 168) X(menu_lerp_speed, 169) X(menu_count_up, 170) X(ban_sprite, 171) \
    X(ban_x, 172) X(ban_y, 173) X(sprite_get_height, 174) X(ban_goal_y, 175) \
    X(ban_max_lerp, 176) X(ban_lerp_speed, 177) X(move_banner, 178) X(font_advance_s, 179) \
    X(script_execute, 180) X(view_camera, 181) X(camera_get_view_x, 182) X(camera_get_view_width, 183) \
    X(move_x, 184) X(draw_get_font, 185) X(lerp, 186) X(sin_oscillate, 187) \
    X(dsin, 188) X(font_plaza_s, 189) X(description, 190) X(string_lower, 191) X(game_confirm, 192) X(game_return, 193) X(draw_option, 194) X(floor, 195) \
    X(comp_init, 196) X(comp_confirm, 197) X(comp_return, 198) X(pad_one, 199) \
    X(pad_two, 200) X(classic, 201) X(game_type, 202)

enum {
#define BOOT_ENUM(name, code) YYC_##name = code,
    BOOT_START_KEYS(BOOT_ENUM)
#undef BOOT_ENUM
};
#endif
