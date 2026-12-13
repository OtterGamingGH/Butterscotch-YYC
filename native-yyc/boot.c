#include "boot_ids.h"
#include "boot.h"
#include "linked.h"
#include "yyc_values.h"
#include <limits.h>
#include <math.h>

typedef struct {
    Slot *(*const *methods)(void *, int);
    Instance instance;
    Slot variables[YYC_game_type - YYC_unlock_knuckles + 1];
} BootInstance;

typedef struct {
    DataWin *game;
    Room *room;
    BootInstance global;
    BootInstance controller;
    BootInstance audio;
    BootInstance fade;
    NativeScene *scene;
    int fade_target;
    int next_room;
    int sound_request;
    bool action1_pressed, start_pressed;
    int font, music, gain_ms;
    unsigned context_depth, keys, option_count;
    int align, colour, confirmed, palette;
    MenuCommand commands[48];
    char translations[20][64];
    Slot elements[7][11];
    unsigned sound_requests;
    Instance *transient;
    const Instance *placed;
    unsigned placed_count;
    Instance *draw_command;
    unsigned draw_count;
    unsigned view_width, view_height;
} StartupRuntime;

extern unsigned native_event(int object, int event, int subtype);
extern void unexpected_call(void);
extern void room_report(const char *);
extern void startup_room_create(BootInstance *, BootInstance *);
extern void boot_object_create(BootInstance *, BootInstance *);
extern void boot_object_alarm(BootInstance *, BootInstance *);
extern void boot_object_alarm1(BootInstance *, BootInstance *);
extern void boot_object_alarm8(BootInstance *, BootInstance *);
extern void fade_object_create(BootInstance *, BootInstance *);
extern void fade_step(BootInstance *, BootInstance *);
extern void fade_alarm0(BootInstance *, BootInstance *);
extern void fade_alarm1(BootInstance *, BootInstance *);
extern void fade_destroy(BootInstance *, BootInstance *);
extern void title_menu_alarm0(BootInstance *, BootInstance *);
extern void title_menu_draw(BootInstance *, BootInstance *);
extern void presents_create(BootInstance *, BootInstance *);
extern void presents2_create(BootInstance *, BootInstance *);
extern void prologue_step(BootInstance *, BootInstance *);
extern void boot_object_step(BootInstance *, BootInstance *);
extern void boot_seed_random(uint32_t);
extern uint32_t boot_next_random(void);
extern double bridge_epsilon;
extern const char boot_genesis_text[], boot_background_text[], boot_utility_text[], boot_action_text[];

static StartupRuntime *runtime;
BootInstance *boot_global;
uint32_t boot_rng_seed, boot_rng_index, boot_rng_words[16];
const Slot boot_undefined = {.kind = 5};
Slot boot_genesis_value, boot_background_value, boot_utility_value, boot_action_value;

static Slot *lookup(void *opaque, int key) {
    BootInstance *actor = opaque;
    if (key < YYC_unlock_knuckles || key > YYC_game_type) unexpected_call();
    return actor->variables + key - YYC_unlock_knuckles;
}

static double number(const Slot *value) {
    if (value->kind != 0 && value->kind != 13) unexpected_call();
    return value->real;
}

static int id_number(const Slot *value) {
    double real = number(value);
    if (!isfinite(real) || real < 0 || real > INT_MAX || trunc(real) != real) unexpected_call();
    return (int)real;
}

int boot_truth(const Slot *value) {
    return value->kind != 5 && number(value) > 0.5;
}

SOFT int boot_compare(const Slot *left, const Slot *right, double eps, int mode) {
    if (mode != 0 && mode != 1) unexpected_call();
    if (left->kind == 5 || right->kind == 5)
        return left->kind == right->kind ? 0 : (left->kind == 5 ? -1 : 1);
    double delta = number(left) - number(right);
    return fabs(delta) <= eps ? 0 : (delta < 0 ? -1 : 1);
}

void boot_set_builtin(BootInstance *actor, int id, int index, const Slot *value) {
    Instance *inst = &actor->instance;
    if (id == YYC_alarm) {
        if ((unsigned)index >= GML_ALARM_COUNT) unexpected_call();
        int delay = id_number(value);
        inst->alarm[index] = delay;
        inst->activeAlarmMask |= 1u << index;
        return;
    }
    if (index != INT_MIN) unexpected_call();
    float scalar = (float)number(value);
    switch (id) {
        case YYC_x: inst->x = scalar; break;
        case YYC_ystart: inst->ystart = scalar; break;
        case YYC_y: inst->y = scalar; break;
        case YYC_depth: inst->depth = (int)scalar; break;
        case YYC_visible: inst->visible = boot_truth(value); break;
        case YYC_vspeed: inst->vspeed = scalar; break;
        case YYC_image_speed: inst->imageSpeed = scalar; break;
        case YYC_image_index: inst->imageIndex = scalar; break;
        default: unexpected_call();
    }
}

void boot_draw_self(BootInstance *self) {
    if (!runtime || self != &runtime->controller || !runtime->draw_command ||
        !self->instance.visible || self->instance.spriteIndex < 0)
        unexpected_call();
    *runtime->draw_command = self->instance;
    ++runtime->draw_count;
}

int boot_instance_exists(BootInstance *self, BootInstance *other, int object) {
    if (!runtime || self != other || object != 1168) unexpected_call();
    const Instance *instance = runtime->transient;
    if (instance && instance->active && instance->objectIndex == object) return 1;
    for (unsigned i = 0; i < runtime->placed_count; ++i) {
        instance = runtime->placed + i;
        if (instance->active && !instance->destroyed && instance->objectIndex == object) return 1;
    }
    return 0;
}

void boot_set_object(int object, int id, int index, const Slot *value) {
    if (!runtime || runtime->audio.instance.objectIndex != object || index != INT_MIN)
        unexpected_call();
    yyc_assign(lookup(&runtime->audio, id), value);
}

static RoomLayer *layer_named(Room *room, const char *name) {
    for (unsigned i = 0; i < room->layerCount; ++i) {
        RoomLayer *layer = room->layers + i;
        if (layer->name && strcmp(layer->name, name) == 0) return layer;
    }
    return NULL;
}

static RoomLayer *layer_id(Room *room, unsigned id) {
    for (unsigned i = 0; i < room->layerCount; ++i)
        if (room->layers[i].id == id) return room->layers + i;
    unexpected_call();
    return NULL;
}

static int authored_next_room(DataWin *game, int current) {
    for (unsigned i = 1; i < game->gen8.roomOrderCount; ++i) {
        if (game->gen8.roomOrder[i - 1] == current)
            return game->gen8.roomOrder[i];
    }
    return -1;
}

void boot_goto_next(void) {
    if (!runtime || !runtime->room || runtime->next_room >= 0) unexpected_call();
    int next = authored_next_room(runtime->game, runtime->room - runtime->game->room.rooms);
    if ((unsigned)next >= runtime->game->room.count || !runtime->game->room.rooms[next].present)
        unexpected_call();
    runtime->next_room = next;
}

extern void comp_room(BootInstance *, BootInstance *);
extern void comp_placement(BootInstance *, BootInstance *);
extern Slot *comp_init(BootInstance *, BootInstance *, Slot *, int, Slot **);
extern Slot *comp_confirm(BootInstance *, BootInstance *, Slot *, int, Slot **);
extern Slot *comp_return(BootInstance *, BootInstance *, Slot *, int, Slot **);
extern Slot *game_init(BootInstance *, BootInstance *, Slot *, int, Slot **);
extern Slot *game_confirm(BootInstance *, BootInstance *, Slot *, int, Slot **);
extern Slot *game_return(BootInstance *, BootInstance *, Slot *, int, Slot **);
extern Slot *main_init(BootInstance *, BootInstance *, Slot *, int, Slot **);
extern Slot *main_confirm(BootInstance *, BootInstance *, Slot *, int, Slot **);

Slot *boot_legacy_call(BootInstance *self, BootInstance *other, Slot *out, int argc,
                       int function, Slot **args) {
    if (!runtime || self != other) unexpected_call();
    if (function == YYC_instance_create_depth) {
        Instance *inst = &runtime->fade.instance;
        if (argc != 4 || inst->active || id_number(args[3]) != 1277 ||
            !native_init_instance(inst, runtime->game, 1277, runtime->game->gen8.lastObj + 1,
                                  number(args[0]), number(args[1]))) unexpected_call();
        inst->depth = number(args[2]);
        *out = (Slot){.real = inst->instanceId};
        return out;
    }
    if (function == YYC_floor && argc == 1) {
        *out = (Slot){.real = floor(number(args[0]))};
        return out;
    }
    if (function == YYC_string_lower && argc == 1) {
        char text[64];
        snprintf(text, sizeof(text), "%s", yyc_string_text(args[0]));
        for (char *p = text; *p; ++p) if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
        yyc_release(out);
        *out = yyc_string_new(text);
        return out;
    }
    if (function == YYC_audio_group_load && argc == 1 && id_number(args[0]) == 16) {
        // Competition requests this bank before changing rooms. Record the request only.
        runtime->sound_request = -16;
        yyc_release(out);
        return out;
    }
    if (function == YYC_script_execute) {
        if (argc != 1) unexpected_call();
        int script = id_number(args[0]);
        if (script == YYC_comp_init) return comp_init(self, other, out, 0, NULL);
        if (script == YYC_comp_confirm) return comp_confirm(self, other, out, 0, NULL);
        if (script == YYC_comp_return) return comp_return(self, other, out, 0, NULL);
        if (script == YYC_menu_main_game_init) return game_init(self, other, out, 0, NULL);
        if (script == YYC_game_return) return game_return(self, other, out, 0, NULL);
        if (script == YYC_game_confirm) return game_confirm(self, other, out, 0, NULL);
        if (script == YYC_menu_main_menu_init) return main_init(self, other, out, 0, NULL);
        if (script == YYC_menu_main_menu_confirm) {
            runtime->confirmed = id_number(lookup(self, YYC_options_id)) + 1;
            return main_confirm(self, other, out, 0, NULL);
        }
        unexpected_call();
    }
    if (function == YYC_array_length && argc == 1) {
        *out = (Slot){.real = runtime->option_count};
        return out;
    }
    if (function == YYC_lerp && argc == 3) {
        double a = number(args[0]);
        *out = (Slot){.real = a + (number(args[1]) - a) * number(args[2])};
        return out;
    }
    if (function == YYC_dsin && argc == 1) {
        *out = (Slot){.real = sin(number(args[0]) * (3.141592653589793 / 180))};
        return out;
    }
    if (function == YYC_draw_get_font && !argc) {
        *out = (Slot){.real = runtime->font};
        return out;
    }
    if (function == YYC_sprite_get_height && argc == 1) {
        int sprite = id_number(args[0]);
        if ((unsigned)sprite >= runtime->game->sprt.count) unexpected_call();
        *out = (Slot){.real = runtime->game->sprt.sprites[sprite].height};
        return out;
    }
    if ((function == YYC_camera_get_view_width || function == YYC_camera_get_view_x) &&
        argc == 1 && !id_number(args[0])) {
        *out = (Slot){.real = function == YYC_camera_get_view_width ? runtime->room->width : 0};
        return out;
    }
    if (function == YYC_string_width) {
        if (argc != 1) unexpected_call();
        if (runtime->font>=2170 && runtime->font<=2172) {
            int advance = runtime->font==2170 ? 14 : runtime->font==2171 ? 10 : 20;
            *out = (Slot){.real = advance * strlen(yyc_string_text(args[0]))};
            return out;
        }
        if ((unsigned)runtime->font >= runtime->game->font.count) unexpected_call();
        const Font *font = runtime->game->font.fonts + runtime->font;
        int width = 0;
        for (const unsigned char *p = (const unsigned char *)yyc_string_text(args[0]); *p; ++p) {
            if (*p >= 128 || !font->glyphLUT[*p]) unexpected_call();
            width += font->glyphLUT[*p]->shift;
        }
        *out = (Slot){.real = width};
        return out;
    }
    if (function == YYC_audio_sound_gain) {
        if (argc != 3 || id_number(args[0]) != 252 || number(args[1]) != 0) unexpected_call();
        runtime->gain_ms = id_number(args[2]);
        menu_audio_fade();
        *out = boot_undefined;
        return out;
    }
    int expected = (function == YYC_layer_set_visible || function == YYC_layer_background_sprite ||
                    function == YYC_layer_background_index) ? 2 : 1;
    if (argc != expected) unexpected_call();
    *out = boot_undefined;
    Room *room = runtime->room;
    RoomLayer *layer;
    int id;
    switch (function) {
        case YYC_room_goto:
            id = id_number(args[0]);
            if ((unsigned)id >= runtime->game->room.count || !runtime->game->room.rooms[id].present)
                unexpected_call();
            // The caller commits the transition after its current event returns.
            runtime->next_room = id;
            break;
        case YYC_room_next:
            *out = (Slot){.real = authored_next_room(runtime->game, id_number(args[0]))};
            break;
        case YYC_layer_get_id:
            layer = layer_named(room, yyc_string_text(args[0]));
            *out = (Slot){.real = layer ? layer->id : -1.0};
            break;
        case YYC_layer_set_visible:
            layer_id(room, id_number(args[0]))->visible = boot_truth(args[1]);
            break;
        case YYC_layer_background_get_id:
            layer = layer_id(room, id_number(args[0]));
            if (!layer->backgroundData) unexpected_call();
            // Each background layer has exactly one element. Use its layer ID
            // as the handle within these bindings.
            *out = (Slot){.real = layer->id};
            break;
        case YYC_layer_background_index:
            layer = layer_id(room, id_number(args[0]));
            if (!layer->backgroundData) unexpected_call();
            layer->backgroundData->firstFrame = (float)number(args[1]);
            break;
        case YYC_layer_background_sprite:
            layer = layer_id(room, id_number(args[0]));
            id = id_number(args[1]);
            if (!layer->backgroundData || (unsigned)id >= runtime->game->sprt.count)
                unexpected_call();
            layer->backgroundData->spriteIndex = id;
            break;
        default: unexpected_call();
    }
    return out;
}

Slot *boot_add_int(Slot *slot, int delta) {
    double sum = number(slot) + delta;
    *slot = (Slot){.real = sum};
    return slot;
}

void boot_get_builtin(BootInstance *actor, int id, int index, Slot *out, int one, int two) {
    if (index != INT_MIN || one || two) unexpected_call();
    double value = 0;
    switch (id) {
        case YYC_visible: value = actor->instance.visible; break;
        case YYC_x: value = actor->instance.x; break;
        case YYC_ystart: value = actor->instance.ystart; break;
        case YYC_y: value = actor->instance.y; break;
        case YYC_vspeed: value = actor->instance.vspeed; break;
        default: unexpected_call();
    }
    yyc_release(out);
    *out = (Slot){.real = value};
}

void boot_read_undefined(BootInstance *actor, int id, int index, Slot *out) {
    if (!runtime || !actor) unexpected_call();
    if (id == YYC_view_camera && index == 0) { *out = (Slot){0}; return; }
    if (id == YYC_room_height) { *out = (Slot){.real = runtime->room->height}; return; }
    if (index != INT_MIN) unexpected_call();
    yyc_release(out);
    if (id == YYC_room && runtime->room)
        *out = (Slot){.real = runtime->room - runtime->game->room.rooms};
    else if (id != YYC_undefined_builtin)
        unexpected_call();
}

// Expose the Action1 press edge to the original input-check call.
Slot *boot_input_check(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (!runtime || self != other || argc != 2 ||
        argv[1]->kind != 5)
        unexpected_call();
    yyc_release(out);
    const char *action = yyc_string_text(argv[0]);
    if (!strcmp(action, "Up") || !strcmp(action, "Down") || !strcmp(action, "Action2")) {
        unsigned mask = !strcmp(action, "Up") ? 4 : !strcmp(action, "Down") ? 8 : 16;
        *out = (Slot){.kind = 13, .real = !!(runtime->keys & mask)};
        return out;
    }
    if (strcmp(action, "Action1") && strcmp(action, "Start")) unexpected_call();
    *out = (Slot){.kind = 13, .real = !strcmp(action, "Start") ?
                   runtime->start_pressed : runtime->action1_pressed};
    return out;
}

Slot *boot_resize_view(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    (void)argv;
    if (!runtime || !runtime->room || self != other || argc != 0) unexpected_call();
    runtime->view_width = runtime->room->width;
    runtime->view_height = runtime->room->height;
    yyc_release(out);
    return out;
}

NATIVE_THUNK(fade_object_create, BootInstance)
NATIVE_THUNK(fade_step, BootInstance)
NATIVE_THUNK(fade_alarm0, BootInstance)
NATIVE_THUNK(fade_alarm1, BootInstance)
static const NativeBinding fade_bindings[] = {
    NATIVE_BIND(0x1f4582c, fade_object_create),
    NATIVE_BIND(0x1f464c8, fade_step),
    NATIVE_BIND(0x1f45e90, fade_alarm0),
    NATIVE_BIND(0x1f4642c, fade_alarm1),
};

void boot_get_object(int object, int id, int index, Slot *out) {
    if (!runtime || object != 91 || id != YYC_depth || index != INT_MIN)
        unexpected_call();
    // objLevelController is placed in rmStart. Its definition provides the
    // persistent controller's depth until full room carry-over is connected.
    yyc_release(out);
    *out = (Slot){.real = runtime->game->objt.objects[object].depth};
}

Slot *boot_subtract_int(Slot *out, const Slot *value, int delta) {
    *out = (Slot){.real = number(value) - delta};
    return out;
}

Slot *boot_subtract_value(Slot *left, const Slot *right) {
    *left = (Slot){.real = number(left) - number(right)};
    return left;
}

int boot_not_equal_int(const Slot *value, int right) {
    return fabs(number(value) - right) > bridge_epsilon;
}

void boot_destroy_fade(BootInstance *self, BootInstance *other, int argc, Slot **argv) {
    if (!runtime || self != &runtime->fade || argc != 0 || argv ||
        native_event(self->instance.objectIndex, 1, 0) != 0x1f45c30)
        unexpected_call();
    fade_destroy(self, other);
    self->instance.active = false;
    self->instance.destroyed = true;
}

// The script creates objFadeRoom, then assigns RoomGoTo after Create returns.
Slot *boot_fade_request(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (!runtime || self != other || argc != 1 || runtime->next_room >= 0)
        unexpected_call();
    int room = id_number(argv[0]);
    if ((unsigned)room >= runtime->game->room.count || !runtime->game->room.rooms[room].present)
        unexpected_call();
    BootInstance *fade = &runtime->fade;
    if (!runtime->scene || fade->instance.active ||
        !native_init_instance(&fade->instance, runtime->game, 1189,
                              runtime->game->gen8.lastObj + 1, self->instance.x, self->instance.y))
        unexpected_call();
    fade->methods = self->methods;
    fade->instance.depth = self->instance.depth - 1;
    NativeActor actor = {&fade->instance, fade, fade_bindings,
                         sizeof(fade_bindings) / sizeof(*fade_bindings)};
    if (!native_spawn(runtime->scene, actor)) unexpected_call();
    *lookup(fade, YYC_room_target) = (Slot){.real = room};
    runtime->fade_target = room;
    yyc_release(out);
    return out;
}

// Capture the original event's cue at the audio boundary. General voice
// management and the full PlaySound script are outside this boot slice.
Slot *boot_audio_request(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (!runtime || self != other || argc != 4) unexpected_call();
    ++runtime->sound_requests;
    if (argv[0]->kind != 5) {
        int sound = id_number(argv[0]);
        if ((unsigned)sound >= runtime->game->sond.count || !runtime->game->sond.sounds[sound].name)
            unexpected_call();
        runtime->sound_request = sound;
        menu_audio_play(sound);
    }
    yyc_release(out);
    return out;
}

void *boot_get_static(int script) {
    // Chance materializes a script-static scope without reading or writing it.
    if (!runtime || (script != YYC_comp_init && script != YYC_comp_confirm && script != YYC_comp_return &&
        script != YYC_chance && script != YYC_zig_to_room &&
        script != YYC_menu_main_menu_init && script != YYC_menu_main_menu_confirm &&
        script != YYC_sin_oscillate && script != YYC_menu_main_game_init &&
        script != YYC_game_confirm && script != YYC_game_return && script != YYC_draw_option)) unexpected_call();
    return &runtime->global;
}

SOFT double boot_irandom(int64_t maximum) {
    if (maximum != 99) unexpected_call();
    uint64_t bits = boot_next_random();
    bits |= (uint64_t)(boot_next_random() & UINT32_C(0x7fffffff)) << 32;
    return (double)(bits % ((uint64_t)maximum + 1));
}

static int attach_instance(BootInstance *actor, DataWin *game, const Room *room, const char *name) {
    for (unsigned i = 0; i < room->gameObjectCount; ++i) {
        const RoomGameObject *source = room->gameObjects + i;
        if ((unsigned)source->objectDefinition >= game->objt.count) return 0;
        const GameObject *object = game->objt.objects + source->objectDefinition;
        if (!object->name || strcmp(object->name, name)) continue;
        return native_init_placed(&actor->instance, game, source);
    }
    return 0;
}

static void bind_runtime(StartupRuntime *state) {
    static Slot *(*const methods[])(void *, int) = {NULL, NULL, lookup, lookup};
    runtime = state;
    boot_global = &state->global;
    state->global.methods = state->controller.methods = state->audio.methods = methods;
}

int startup_route(DataWin *game, const Room *start, int *boot_room) {
    if (strcmp(start->name, "rmStart") || start->creationCodeId != 2573) return 0;
    StartupRuntime state = {.game = game, .next_room = -1};
    if (!attach_instance(&state.audio, game, start, "objAudioManager")) return 0;
    bind_runtime(&state);
    const int destinations[] = {10, 78, 79, 80};
    int passed = 1;
    for (unsigned flags = 0; flags < 8; ++flags) {
        for (unsigned bit = 0; bit < 3; ++bit)
            *lookup(boot_global, YYC_unlock_knuckles + bit) =
                (Slot){.kind = 13, .real = !!(flags & (1u << bit))};
        *lookup(boot_global, YYC_room_type) = (Slot){.real = 5};
        state.next_room = -1;
        startup_room_create(&state.controller, &state.controller);
        unsigned branch = flags & 1 ? 1 : flags & 2 ? 2 : flags & 4 ? 3 : 0;
        Slot *kind = lookup(boot_global, YYC_room_type);
        if (state.next_room != destinations[branch] || kind->kind != 0 || kind->real != 0) {
            char line[180];
            snprintf(line,sizeof(line),"rmStart flags=%u room=%d expected=%d type=%u value=%.2f\n",
                     flags,state.next_room,destinations[branch],kind->kind,kind->real);
            room_report(line);
            passed=0;
        }
        if (!flags) *boot_room = state.next_room;
    }
    runtime = NULL;
    boot_global = NULL;
    return passed;
}

NATIVE_THUNK(boot_object_create, BootInstance)
NATIVE_THUNK(boot_object_alarm, BootInstance)
NATIVE_THUNK(boot_object_alarm1, BootInstance)
NATIVE_THUNK(boot_object_alarm8, BootInstance)
NATIVE_THUNK(boot_object_step, BootInstance)
NATIVE_THUNK(prologue_step, BootInstance)
extern void title_room_create(BootInstance *, BootInstance *);
extern void title_circle(BootInstance *, BootInstance *);
extern void title_logo(BootInstance *, BootInstance *);
extern void title_tails(BootInstance *, BootInstance *);
extern void title_create(BootInstance *, BootInstance *);
extern void title_step(BootInstance *, BootInstance *);
NATIVE_THUNK(title_create, BootInstance)
NATIVE_THUNK(title_step, BootInstance)
NATIVE_THUNK(title_menu_alarm0, BootInstance)
NATIVE_THUNK(title_menu_draw, BootInstance)

static const NativeBinding boot_bindings[] = {
    NATIVE_BIND(0x1f9d0bc, boot_object_create),
    NATIVE_BIND(0x1f9db4c, boot_object_alarm),
    NATIVE_BIND(0x1f9e298, boot_object_alarm1),
    NATIVE_BIND(0x1fa1000, boot_object_alarm8),
    NATIVE_BIND(0x1fa1928, boot_object_step),
};
static const NativeBinding title_bindings[] = {
    NATIVE_BIND(0x1fc2b90, title_create),
    NATIVE_BIND(0x1fc4608, title_step),
    NATIVE_BIND(0x1fc4380, title_menu_alarm0),
    NATIVE_BIND(0x1fc5b54, title_menu_draw),
};
static const NativeBinding prologue_bindings[] = {
    NATIVE_BIND(0x2035c98, prologue_step),
};

// Execute the Create handler against the room that supplies the real
// instance, then leave its layer changes on that payload for the renderer.
static int exercise_boot(DataWin *game, const Room *start, Room *room, unsigned seed, int language,
                         Instance *output, int *skip_room) {
    StartupRuntime state = {.game = game, .room = room, .next_room = -1, .sound_request = -1};
    if (!attach_instance(&state.audio, game, start, "objAudioManager") ||
        !attach_instance(&state.controller, game, room, "objBootUp") ||
        native_event(state.controller.instance.objectIndex, 0, 0) != 0x1f9d0bc)
        return 0;
    RoomLayer *genesis = layer_named(room, "Genesis");
    RoomLayer *background = layer_named(room, "Background");
    if (!genesis || !background || !background->backgroundData) return 0;
    int original_sprite = background->backgroundData->spriteIndex;
    bind_runtime(&state);
    boot_genesis_value = yyc_string_new(boot_genesis_text);
    boot_background_value = yyc_string_new(boot_background_text);
    *lookup(boot_global, YYC_language) = (Slot){.real = language};
    *lookup(&state.audio, YYC_state) = (Slot){.real = 1};
    boot_seed_random(seed);
    int alternate = boot_irandom(99) <= 50;
    boot_seed_random(seed);
    Instance *inst = &state.controller.instance;
    NativeActor actors[2] = {{inst, &state.controller, boot_bindings,
                               sizeof(boot_bindings) / sizeof(*boot_bindings)}};
    NativeScene scene = {actors, 1, 2};
    state.scene = &scene;
    int passed = native_create(actors, scene.count) && inst->y == -48 && inst->alarm[0] == 128 && inst->activeAlarmMask == 1 &&
                 inst->imageSpeed == 0 && inst->imageIndex == (language == 11 ? 1 : 0) &&
                 !boot_truth(lookup(&state.controller, YYC_move)) &&
                 !boot_truth(lookup(&state.controller, YYC_done)) &&
                 number(lookup(&state.controller, YYC_timer)) == 0 &&
                 number(lookup(&state.audio, YYC_state)) == 0 &&
                 !genesis->visible &&
                 background->backgroundData->spriteIndex == (alternate ? 2394 : original_sprite);
    if (!passed) {
        char line[180];
        snprintf(line, sizeof(line),
                 "Boot state seed=%u language=%d y=%.1f alarm=%d image=%.1f visible=%d sprite=%d expected=%d\n",
                 seed, language, inst->y, inst->alarm[0], inst->imageIndex, genesis->visible,
                 background->backgroundData->spriteIndex, alternate ? 2394 : original_sprite);
        room_report(line);
    }
    if (passed) {
        int object = inst->objectIndex;
        passed = native_event(object, 3, 0) == 0x1fa1928 &&
                 native_event(object, 2, 0) == 0x1f9db4c &&
                 native_event(object, 2, 1) == 0x1f9e298;
        boot_utility_value = yyc_string_new(boot_utility_text);
        boot_action_value = yyc_string_new(boot_action_text);
        *lookup(boot_global, YYC_sfx_volume) = (Slot){.real = 1};
        // The original Step handler rejects the press before the threshold.
        // On tick 3 it schedules Alarm 8 on the next timer pass.
        for (int tick = 1; passed && tick <= (skip_room ? 4 : 277); ++tick) {
            state.action1_pressed = skip_room && (tick == 1 || tick == 3);
            state.sound_request = -1;
            if (!native_scene_step(&scene)) {
                passed = 0;
                break;
            }
            if (skip_room) {
                passed = tick < 4 ?
                    state.next_room < 0 && inst->alarm[8] == (tick == 3 ? 1 : -1) :
                    state.next_room == -1 && state.fade_target > 0 && inst->alarm[8] == -1 &&
                    state.sound_requests == 1 && scene.count == 2 &&
                    state.fade.instance.createEventFired && state.fade.instance.alarm[0] == 4 &&
                    state.fade.variables[YYC_red - YYC_unlock_knuckles].real == 255;
                if (!passed) {
                    char line[160];
                    snprintf(line, sizeof(line),
                             "Boot Action1 tick=%d alarm8=%d destination=%d cues=%u actors=%u fade alarm=%d\n",
                             tick, inst->alarm[8], state.fade_target, state.sound_requests,
                             scene.count, state.fade.instance.alarm[0]);
                    room_report(line);
                }
                continue;
            }
            int cue = tick == 128 ? 34 : tick == 218 ? 116 : -1;
            float y = tick < 218 ? -48 : -48 + 2 * (tick - 217);
            passed = number(lookup(&state.controller, YYC_timer)) == tick &&
                     genesis->visible == (tick >= 128) && inst->y == y &&
                     state.sound_request == cue;
            if (tick == 128)
                passed &= inst->alarm[0] == -1 && inst->alarm[1] == 90 &&
                          inst->activeAlarmMask == 2 && background->backgroundData->firstFrame == 1;
            if (tick == 218)
                passed &= inst->alarm[1] == -1 && inst->activeAlarmMask == 0 &&
                          boot_truth(lookup(&state.controller, YYC_move)) && inst->vspeed == 2;
            if (!passed) {
                char line[180];
                snprintf(line,sizeof(line),
                         "Boot tick=%d timer=%.1f alarm0=%d alarm1=%d layer=%d y=%.1f cue=%d\n",
                         tick,number(lookup(&state.controller, YYC_timer)),inst->alarm[0],
                         inst->alarm[1],genesis->visible,inst->y,state.sound_request);
                room_report(line);
            }
        }
        if (passed && skip_room) {
            unsigned ticks = 0;
            while (state.fade.instance.active && ticks++ < 120) {
                if (!native_scene_step(&scene)) { passed = 0; break; }
            }
            passed = passed && state.fade.instance.destroyed && state.next_room == state.fade_target;
            if (!passed) room_report("FAIL: original FadeRoom did not request its destination\n");
        }
        yyc_release(&boot_utility_value);
        yyc_release(&boot_action_value);
    }
    if (passed && output) *output = *inst;
    if (passed && skip_room) *skip_room = state.next_room;
    yyc_release(&boot_genesis_value);
    yyc_release(&boot_background_value);
    passed &= yyc_live_strings() == 0;
    runtime = NULL;
    boot_global = NULL;
    return passed;
}


int startup_boot_object(DataWin *game, const Room *start, Room *room, unsigned seed, int language,
                        Instance *output) {
    return exercise_boot(game, start, room, seed, language, output, NULL);
}

int startup_boot_skip(DataWin *game, const Room *start, Room *room, int *target) {
    return exercise_boot(game, start, room, 0, 0, NULL, target);
}

int startup_title_prompt(DataWin *game, const Room *room, Instance *command) {
    StartupRuntime state = {.game = game, .draw_command = command};
    if (!room->payloadLoaded || strcmp(room->name, "rmTitleScreen") ||
        !attach_instance(&state.controller, game, room, "objTSmenu") ||
        native_event(state.controller.instance.objectIndex, 2, 0) != 0x1fc4380 ||
        native_event(state.controller.instance.objectIndex, 8, 0) != 0x1fc5b54 ||
        game->objt.count <= 1168 ||
        strcmp(game->objt.objects[1168].name, "obj_effect_genaric_white_flash"))
        return 0;

    Instance *placed = calloc(room->gameObjectCount, sizeof(*placed));
    if (!placed || !native_stage_room(placed, room->gameObjectCount, game, room)) {
        free(placed);
        return 0;
    }
    state.placed = placed;
    state.placed_count = room->gameObjectCount;
    for (unsigned i = 0; i < state.placed_count; ++i) {
        if (placed[i].instanceId == state.controller.instance.instanceId) {
            state.controller.instance = placed[i];
            break;
        }
    }

    // Model the transient flash that Setup will create. The original menu
    // alarm decides whether to wait or become visible.
    Instance flash = {.active = true, .objectIndex = 1168};
    state.transient = &flash;
    bind_runtime(&state);
    Instance *menu = &state.controller.instance;
    const NativeActor actors[] = {
        {menu, &state.controller, title_bindings, sizeof(title_bindings) / sizeof(*title_bindings)},
        {&flash, NULL, NULL, 0},
    };
    menu->visible = false;
    menu->alarm[0] = 1;
    menu->activeAlarmMask = 1;
    int ok = native_alarms(actors, 2) && !menu->visible &&
             menu->alarm[0] == 1 && menu->activeAlarmMask == 1 &&
             native_draw(actors, 2) && state.draw_count == 0;
    flash.active = false;
    ok = ok && native_alarms(actors, 2) && menu->visible &&
         menu->alarm[0] == -1 && menu->activeAlarmMask == 0 &&
         native_draw(actors, 2);
    ok &= state.draw_count == 1;
    runtime = NULL;
    boot_global = NULL;
    free(placed);
    return ok;
}


int startup_prologue_skip(DataWin *game, Room *room, int *target) {
    StartupRuntime state = {.game = game, .room = room, .next_room = -1};
    if (!room->payloadLoaded ||
        !attach_instance(&state.controller, game, room, "objPrologueText") ||
        native_event(state.controller.instance.objectIndex, 3, 0) != 0x2035c98)
        return 0;

    state.audio.instance.objectIndex = 94;  // Persistent objAudioManager from rmStart.
    bind_runtime(&state);
    *lookup(boot_global, YYC_room_type) = (Slot){.real = -1};
    *lookup(boot_global, YYC_score) = (Slot){.real = 99};
    *lookup(&state.audio, YYC_state) = (Slot){.real = 1};
    int expected_score;
    switch (room->creationCodeId) {
        case 2576:
            presents_create(&state.controller, &state.controller);
            expected_score = 0;
            break;
        case 2579:
            presents2_create(&state.controller, &state.controller);
            expected_score = 99;
            break;
        default: unexpected_call();
    }
    int created = number(lookup(boot_global, YYC_room_type)) == 0 &&
                  number(lookup(boot_global, YYC_score)) == expected_score &&
                  number(lookup(&state.audio, YYC_state)) == 0 &&
                  state.view_width == 400 && state.view_height == 224;
    boot_action_value = yyc_string_new(boot_action_text);
    const NativeActor actor = {&state.controller.instance, &state.controller, prologue_bindings, 1};
    int ok = created && native_step(&actor, 1) && state.next_room == -1;
    state.action1_pressed = true;
    ok = ok && native_step(&actor, 1);
    *target = state.next_room;
    yyc_release(&boot_action_value);
    runtime = NULL;
    boot_global = NULL;
    return ok && state.next_room >= 0 && yyc_live_strings() == 0;
}

// Flat arrays for objTSmenu and parMenuObject are owned by the active room.
extern const char title_text[];
Slot title_strings[10];

Slot *title_element(Slot *slot, int index) {
    const int keys[] = {YYC_letters, YYC_yy, YYC_y_spd, YYC_y_timer, YYC_options, YYC_move_x, YYC_description};
    if ((unsigned)index >= 11) unexpected_call();
    for (unsigned i = 0; i < 7; ++i)
        if (slot == lookup(&runtime->controller, keys[i])) {
            Slot *base = runtime->elements[i];
            if (i == 4 && runtime->option_count <= (unsigned)index) runtime->option_count = index + 1;
            memcpy(&slot->real, &base, sizeof(base));
            return base + index;
        }
    unexpected_call();
    return NULL;
}

void title_push(void *owner) {
    if (!runtime || !owner || ++runtime->context_depth > 8) unexpected_call();
}

void title_pop(unsigned count) {
    if (!runtime || runtime->context_depth < count) unexpected_call();
    runtime->context_depth -= count;
}

SOFT Slot *title_multiply(Slot *out, const Slot *value, double factor) {
    *out = (Slot){.real = number(value) * factor};
    return out;
}

SOFT Slot *title_divide(Slot *out, const Slot *value, double divisor) {
    if (!divisor) unexpected_call();
    return title_multiply(out, value, 1 / divisor);
}

int title_index(const Slot *value) { return id_number(value); }

void title_font(int font) {
    if ((unsigned)font >= runtime->game->font.count && (font<2170 || font>2172)) unexpected_call();
    runtime->font = font;
}

Slot *title_font_fix(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (self != other || argc) unexpected_call();
    // Native atlas glyphs are positioned directly without a runner baseline adjustment.
    yyc_release(out);
    *out = (Slot){0};
    return out;
}

Slot *title_set_music(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (self != other || argc != 4 || id_number(argv[0]) != 23 || number(argv[1]) ||
        number(argv[2]) || id_number(argv[3]) != 23) unexpected_call();
    runtime->music = id_number(argv[0]);
    yyc_release(out);
    return out;
}

Slot *title_unload_audio(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    // No audio banks are resident in this standalone scene.
    if (self != other || argc != 1 || (argv[0]->kind != 5 && id_number(argv[0])!=16)) unexpected_call();
    yyc_release(out);
    return out;
}

void title_set_transition(const Slot *id, int key, int index, Slot *value) {
    if (key == YYC_room_target && index == INT_MIN && id_number(id) == runtime->fade.instance.instanceId) {
        runtime->fade_target = id_number(value);
        return;
    }
    if (id_number(id) != runtime->fade.instance.instanceId || index != INT_MIN ||
        (key != YYC_delay && key != YYC_fps)) unexpected_call();
    yyc_assign(lookup(&runtime->fade, key), value);
}

int startup_title_play(DataWin *game, Room *room, int input, TitleFrame frame) {
    StartupRuntime state = {.game = game, .room = room, .next_room = -1};
    Instance placed[10], command;
    if (!room->payloadLoaded || room->creationCodeId != 2582 || room->gameObjectCount != 10 ||
        !native_stage_room(placed, 10, game, room)) return -1;
    bind_runtime(&state);
    state.audio.instance.objectIndex = 94;
    state.placed = placed;
    state.placed_count = 10;
    state.draw_command = &command;
    *lookup(boot_global, YYC_view_width) = (Slot){.real = room->width};
    *lookup(boot_global, YYC_sfx_volume) = (Slot){.real = 1};
    const char *p = title_text;
    for (int i = 0; i < 10; ++i) {
        title_strings[i] = yyc_string_new(p);
        p += strlen(p) + 1;
    }
    int result = -1, menu = -1;
    NativeActor actor = {&state.controller.instance, &state.controller, title_bindings,
                         sizeof(title_bindings) / sizeof(*title_bindings)};
    for (unsigned i = 0; i < 10; ++i) {
        BootInstance local = {.methods = state.controller.methods, .instance = placed[i]};
        switch (room->gameObjects[i].creationCode) {
            case 2583: title_circle(&local, &local); break;
            case 2584: title_logo(&local, &local); break;
            case 2585: title_tails(&local, &local); break;
            case -1: break;
            default: goto done;
        }
        placed[i] = local.instance;
        if (local.instance.objectIndex == 1269) {
            state.controller.instance = local.instance;
            menu = i;
            if (!native_create(&actor, 1)) goto done;
        }
    }
    if (menu < 0) goto done;
    title_room_create(&state.controller, &state.controller);
    if (state.view_width != 400 || state.view_height != 224 || state.music != 23) goto done;
    for (unsigned tick = 0; frame || tick < 240; ++tick) {
        state.draw_count = 0;
        if (!native_step(&actor, 1) || !native_draw(&actor, 1) || state.context_depth) goto done;
        placed[menu] = state.controller.instance;
        placed[menu].visible = state.draw_count == 1;
        if (state.draw_count) placed[menu] = command;
        if (state.fade.instance.active) {
            if (state.sound_request != 122 || state.gain_ms != 1000 ||
                number(lookup(&state.fade, YYC_fps)) != 2 ||
                number(lookup(&state.fade, YYC_delay)) != 16) goto done;
            result = state.fade_target;
            break;
        }
        int keys = frame ? frame(room, placed, tick) : (tick == 150 ? input : 0);
        if (keys < 0) { result = 0; break; }
        state.action1_pressed = keys & 1;
        state.start_pressed = keys & 2;
    }
done:
    for (int i = 0; i < 10; ++i) yyc_release(title_strings + i);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 11; ++j) yyc_release(&state.elements[i][j]);
    runtime = NULL;
    boot_global = NULL;
    return yyc_live_strings() ? -1 : result;
}

extern const char menu_keys[], menu_controls[];
Slot menu_strings[26];

Slot *menu_translate(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (argc != 1) unexpected_call();
    for (int i = 0; i < 20; ++i) {
        if (strcmp(yyc_string_text(argv[0]), yyc_string_text(menu_strings + 6 + i))) continue;
        yyc_release(out);
        *out = yyc_string_new(runtime->translations[i]);
        return out;
    }
    unexpected_call();
    return NULL;
}

void menu_colour(int colour) { runtime->colour = colour; }
void menu_align(int align) { runtime->align = align; }

static MenuCommand *menu_command(float x, float y) {
    if (runtime->draw_count >= 48) unexpected_call();
    MenuCommand *cmd = &runtime->commands[runtime->draw_count++];
    *cmd = (MenuCommand){.x=x, .y=y, .sprite=-1, .sx=1, .sy=1, .palette=runtime->palette, .font=runtime->font, .colour=runtime->colour, .align=runtime->align};
    return cmd;
}

SOFT void menu_sprite(BootInstance *self, int sprite, int image, float x, float y) {
    MenuCommand *cmd = menu_command(x,y);
    cmd->sprite = sprite;
    cmd->image = image;
}

SOFT void menu_sprite_ext(BootInstance *self, int sprite, int image, float x, float y,
                          float sx, float sy, float angle, int colour, float alpha) {
    if (angle || alpha != 1) unexpected_call();
    MenuCommand *cmd = menu_command(x,y);
    cmd->sprite = sprite;
    cmd->image = image;
    cmd->sx = sx;
    cmd->sy = sy;
    cmd->colour = colour;
}

Slot *menu_palette(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **args) {
    if (argc != 3 || (id_number(args[0]) != 2488 && id_number(args[0]) != 2173)) unexpected_call();
    runtime->palette = id_number(args[1]);
    yyc_release(out);
    return out;
}

Slot *menu_palette_reset(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **args) {
    if (argc) unexpected_call();
    runtime->palette = 0;
    yyc_release(out);
    return out;
}

Slot *menu_text(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (argc != 3) unexpected_call();
    MenuCommand *cmd = menu_command(number(argv[0]), number(argv[1]));
    snprintf(cmd->text, sizeof(cmd->text), "%s", yyc_string_text(argv[2]));
    yyc_release(out);
    return out;
}

Slot *menu_item(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (argc != 4) unexpected_call();
    return menu_text(self,other,out,3,argv);
}

Slot *menu_min(Slot *out, int argc, Slot **argv) {
    if (argc != 2) unexpected_call();
    *out = (Slot){.real = fmin(number(argv[0]), number(argv[1]))};
    return out;
}

Slot *menu_exit(BootInstance *self, BootInstance *other, Slot *out, int argc, Slot **argv) {
    if (argc) unexpected_call();
    runtime->confirmed = 4;
    yyc_release(out);
    return out;
}

extern void main_room(BootInstance *, BootInstance *);
extern void main_placement(BootInstance *, BootInstance *);
extern void menu_user(BootInstance *, BootInstance *);
void menu_event_user(BootInstance *self, BootInstance *other, int event) {
    if (event) unexpected_call();
    menu_user(self,other);
}

#define MENU_EVENT(name) extern void name(BootInstance *, BootInstance *); NATIVE_THUNK(name, BootInstance)
MENU_EVENT(menu_create)
MENU_EVENT(menu_alarm0)
MENU_EVENT(menu_alarm1)
MENU_EVENT(menu_alarm2)
MENU_EVENT(menu_alarm3)
MENU_EVENT(menu_step)
MENU_EVENT(menu_draw)
static const NativeBinding menu_bindings[] = {
    NATIVE_BIND(0x1fe41f4, menu_create), NATIVE_BIND(0x1fe63a0, menu_alarm0),
    NATIVE_BIND(0x1fe7578, menu_alarm1), NATIVE_BIND(0x1fe6228, menu_alarm2),
    NATIVE_BIND(0x1fe6308, menu_alarm3), NATIVE_BIND(0x1fe77c0, menu_step),
    NATIVE_BIND(0x1feaab0, menu_draw),
};

static int read_menu_strings(StartupRuntime *state) {
    FILE *f = fopen("ux0:data/stt-yyc/assets/data/english.json","rb");
    if (!f) return 0;
    char line[512], key[64], text[64];
    while (fgets(line,sizeof(line),f)) {
        if (sscanf(line," \"%63[^\"]\" : \"%63[^\"]\"",key,text)!=2) continue;
        for (int i=0;i<20;++i)
            if (!strcmp(key,yyc_string_text(menu_strings+6+i))) strcpy(state->translations[i],text);
    }
    fclose(f);
    for (int i=0;i<20;++i) if (!state->translations[i][0]) return 0;
    return 1;
}

void menu_destroy(BootInstance *self, BootInstance *other, int argc, Slot **argv) {
    if (self != other || argc || self != &runtime->controller) unexpected_call();
    self->instance.destroyed = true;
    self->instance.active = false;
}

static void clear_menu(StartupRuntime *state) {
    for (int i=0;i<7;++i) for (int j=0;j<11;++j) yyc_release(&state->elements[i][j]);
    for (int i=YYC_unlock_knuckles;i<=YYC_game_type;++i) yyc_release(lookup(&state->controller,i));
    state->option_count=0;
}

int startup_main_play(DataWin *game, Room *room, int input, MenuFrame frame) {
    StartupRuntime state = {.game=game,.room=room,.colour=0xffffff};
    Instance placed[18];
    if (!room->payloadLoaded || (room->creationCodeId!=2597 && room->creationCodeId!=2605) || room->gameObjectCount!=18 ||
        !native_stage_room(placed,18,game,room) || room->gameObjects[17].creationCode!=room->creationCodeId+1) return -1;
    bind_runtime(&state);
    state.controller.instance=placed[17];
    *lookup(boot_global,YYC_font_advance_s)=(Slot){.real=2170};
    *lookup(boot_global,YYC_font_small)=(Slot){.real=2171};
    *lookup(boot_global,YYC_font_plaza_s)=(Slot){.real=2172};
    *lookup(boot_global,YYC_view_width)=(Slot){.real=room->width};
    *lookup(boot_global,YYC_sfx_volume)=(Slot){.real=1};
    const char *p=menu_controls;
    for (int i=0;i<26;++i) {
        if (i==6) p=menu_keys;
        menu_strings[i]=yyc_string_new(p);
        p+=strlen(p)+1;
    }
    int result=-1;
    boot_seed_random(0x535454);
    NativeActor shapes[18];
    unsigned shape_count=0;
    LinkedActor *linked=calloc(room->gameObjectCount,sizeof(*linked));
    if (!linked) goto done;
    for (unsigned i=0;i<room->gameObjectCount;++i) {
        if (placed[i].objectIndex<1482 || placed[i].objectIndex>1487) continue;
        LinkedActor *body=linked+shape_count;
        linked_init(body,placed+i,game);
        shapes[shape_count++]=(NativeActor){.instance=placed+i,.linked=body};
        if (!linked_dispatch(body,14,0)) goto done;
    }
    NativeScene shape_scene={shapes,shape_count,18};
    for (unsigned i=0;i<shape_count;i++) linked[i].scene=&shape_scene;
    if (!native_create(shapes,shape_count)) goto done;
    NativeActor actor={&state.controller.instance,&state.controller,menu_bindings,
                       sizeof(menu_bindings)/sizeof(*menu_bindings)};
    if (!read_menu_strings(&state) || !native_create(&actor,1)) goto done;
    int competition=room->creationCodeId==2605;
    if (competition) {
        comp_placement(&state.controller,&state.controller);
        comp_room(&state.controller,&state.controller);
    } else {
        main_placement(&state.controller,&state.controller);
        main_room(&state.controller,&state.controller);
    }
    unsigned changes=0;
    for (unsigned tick=0;frame || tick<500;++tick) {
        state.draw_count=0;
        if (!native_scene_step(&shape_scene) || !native_step(&actor,1) || !native_draw(&actor,1) || state.context_depth) goto done;
        if (state.confirmed==4) { result=4; break; }
        if (state.fade.instance.active) {
            if ((unsigned)state.fade_target>=game->room.count ||
                !game->room.rooms[state.fade_target].present) goto done;
            result=state.fade_target;
            break;
        }
        if (frame && state.keys) {
            char line[128];
            snprintf(line,sizeof(line),"Mode select: input=%u options=%u selected=%d\n",
                     state.keys,state.option_count,id_number(lookup(&state.controller,YYC_options_id)));
            room_report(line);
        }
        if (state.controller.instance.destroyed) {
            // Defer replacement until the old Step has returned, preserving NextMenu.
            int next=id_number(lookup(&state.controller,YYC_next_menu));
            if (next!=YYC_menu_main_game_init && next!=YYC_menu_main_menu_init) goto done;
            clear_menu(&state);
            state.controller.instance=placed[17];
            state.controller.instance.instanceId=game->gen8.lastObj + 2 + changes++;
            if (!native_create(&actor,1)) goto done;
            *lookup(&state.controller,YYC_init_script)=(Slot){.real=next};
            state.confirmed=0;
        }
        int keys=frame ? frame(room,placed,state.commands,state.draw_count,tick) :
            competition ? (tick>=120 && tick<120+input*15 && tick%15==0 ? 8 : tick==220 ? (input==5 ? 16 : 1) : 0) :
            tick==120 ? 8 : tick==140 ? (input==1 || input>=5 ? 4 : input>2 ? 8 : 0) :
            tick==150 && input==4 ? 8 : tick==160 ? 1 :
            tick==320 && input==6 ? 8 : tick==350 ? (input==1 ? 16 : 1) : 0;
        if (!competition && !frame && input==1 && (tick==121 || tick==141 || tick==340 || tick==490)) {
            int index=id_number(lookup(&state.controller,YYC_options_id));
            if ((tick==121 && index!=1) || (tick==141 && index!=0) ||
                (tick==340 && state.option_count!=3) || (tick==490 && state.option_count!=4)) goto done;
            if (tick==490) { result=1; break; }
        }
        if (keys<0) {result=0;break;}
        state.keys=keys;
        state.action1_pressed=keys&1;
        state.start_pressed=keys&2;
    }
done:
    for (unsigned i=0;i<shape_count;++i) linked_clear(linked+i);
    free(linked);
    for (int i=0;i<26;++i) yyc_release(menu_strings+i);
    clear_menu(&state);
    runtime=NULL;
    boot_global=NULL;
    return yyc_live_strings() ? -1 : result;
}

Slot *menu_nine(BootInstance *self,BootInstance *other,Slot *out,int argc,Slot **a) {
    if (argc!=6 || id_number(a[0])!=2274 || number(a[5])) unexpected_call();
    MenuCommand *cmd=menu_command(number(a[1]),number(a[2]));
    cmd->sprite=2274;
    cmd->sx=number(a[3]);
    cmd->sy=number(a[4]);
    yyc_release(out);
    return out;
}

Slot *menu_extended(BootInstance *self,BootInstance *other,Slot *out,int argc,Slot **a) {
    if (argc!=5 || runtime->font!=2171 || runtime->align) unexpected_call();
    menu_text(self,other,out,3,a);
    MenuCommand *cmd=runtime->commands+runtime->draw_count-1;
    cmd->line_height=id_number(a[3]);
    cmd->wrap=id_number(a[4]);
    return out;
}
