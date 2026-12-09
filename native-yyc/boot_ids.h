#ifndef STT_YYC_BOOT_IDS_H
#define STT_YYC_BOOT_IDS_H

#define BOOT_START_KEYS(X) \
    X(unlock_knuckles, 60) X(unlock_fang, 61) X(unlock_metal, 62) X(room_type, 63) \
    X(language, 64) X(timer, 65) X(y, 66) X(alarm, 67) X(move, 68) X(done, 69) \
    X(image_speed, 70) X(image_index, 71) X(state, 72) X(sfx_volume, 73) X(vspeed, 74) X(undefined_builtin, 75) \
    X(red, 76) X(green, 77) X(blue, 78) X(fps, 79) \
    X(room_goto, 80) X(layer_get_id, 81) X(layer_set_visible, 82) \
    X(layer_background_get_id, 83) X(layer_background_sprite, 84) X(chance, 85) \
    X(layer_background_index, 86) X(instance_create_layer, 87) X(room, 88) X(room_next, 89) X(visible, 90) X(depth, 91) \
    X(room_target, 92) X(delay, 93) X(score, 94)

enum {
#define BOOT_ENUM(name, code) YYC_##name = code,
    BOOT_START_KEYS(BOOT_ENUM)
#undef BOOT_ENUM
};
#endif
