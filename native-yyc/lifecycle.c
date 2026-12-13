#include "linked.h"
#include <stdio.h>

enum {
    EVENT_CREATE = 0, EVENT_ALARM = 2, EVENT_STEP = 3, EVENT_DRAW = 8,
    STEP_NORMAL = 0, STEP_BEGIN = 1, STEP_END = 2
};

extern unsigned native_event(int object, int event, int subtype);
extern void room_report(const char *);

static bool dispatch(const NativeActor *actor, int event, int subtype) {
    unsigned address = native_event(actor->instance->objectIndex, event, subtype);
    if (!address) return true;
    for (unsigned i = 0; i < actor->binding_count; ++i) {
        const NativeBinding *binding = actor->bindings + i;
        if (binding->address == address) {
            binding->invoke(actor->abi_actor);
            return true;
        }
    }
    if (actor->linked && actor->linked->inst==actor->instance &&
        linked_dispatch(actor->linked,event,subtype)) return true;
    char message[128];
    snprintf(message, sizeof(message), "Unbound YYC event: object=%d event=%d subtype=%d address=0x%x\n",
             actor->instance->objectIndex, event, subtype, address);
    room_report(message);
    return false;
}

static bool dispatch_all(const NativeActor *actors, unsigned count, int event, int subtype) {
    for (unsigned i = 0; i < count; ++i) {
        const Instance *inst = actors[i].instance;
        if (inst->active && !inst->destroyed && (event != EVENT_DRAW || inst->visible) &&
            !dispatch(actors + i, event, subtype))
            return false;
    }
    return true;
}

bool native_init_instance(Instance *inst, const DataWin *game, int object, uint32_t id,
                          float x, float y) {
    if ((unsigned)object >= game->objt.count || !game->objt.objects[object].present) return false;
    const GameObject *definition = game->objt.objects + object;
    *inst = (Instance){
        .instanceId = id, .objectIndex = object, .active = true,
        .x = x, .xstart = x, .xprevious = x, .y = y, .ystart = y, .yprevious = y,
        .spriteIndex = definition->spriteId, .maskIndex = definition->textureMaskId,
        .visible = definition->visible, .solid = definition->solid, .persistent = definition->persistent,
        .depth = definition->depth, .layer = -1,
        .imageSpeed = 1, .imageAlpha = 1, .imageXscale = 1, .imageYscale = 1,
        .imageBlend = 0xffffff, .pathIndex = -1, .pathScale = 1, .timelineIndex = -1,
        .timelineSpeed = 1, .gravityDirection = 270
    };
    for (unsigned i = 0; i < GML_ALARM_COUNT; ++i) inst->alarm[i] = -1;
    return true;
}

bool native_init_placed(Instance *inst, const DataWin *game, const RoomGameObject *source) {
    if (!native_init_instance(inst, game, source->objectDefinition, source->instanceID,
                              source->x, source->y))
        return false;
    inst->imageAngle = source->rotation;
    inst->imageAlpha = (source->color >> 24) / 255.0f;
    inst->imageBlend = source->color & 0xffffff;
    inst->imageXscale = source->scaleX;
    inst->imageYscale = source->scaleY;
    inst->imageIndex = source->imageIndex;
    inst->imageSpeed = source->imageSpeed;
    return true;
}

bool native_stage_room(Instance *instances, unsigned capacity, const DataWin *game,
                       const Room *room) {
    if (!room->payloadLoaded || capacity < room->gameObjectCount) return false;
    for (unsigned i = 0; i < room->gameObjectCount; ++i) {
        if (!native_init_placed(instances + i, game, room->gameObjects + i)) return false;
    }
    for (unsigned i = 0; i < room->layerCount; ++i) {
        const RoomLayer *layer = room->layers + i;
        const RoomLayerInstancesData *entries = layer->instancesData;
        if (!entries) continue;
        for (unsigned j = 0; j < entries->instanceCount; ++j) {
            for (unsigned k = 0; k < room->gameObjectCount; ++k) {
                if (instances[k].instanceId != entries->instanceIds[j]) continue;
                instances[k].layer = layer->id;
                instances[k].depth = layer->depth;
                break;
            }
        }
    }
    return true;
}

bool native_spawn(NativeScene *scene, NativeActor actor) {
    if (scene->count >= scene->capacity) return false;
    for (unsigned i = 0; i < scene->count; ++i) {
        if (scene->actors[i].instance->instanceId == actor.instance->instanceId) return false;
    }
    if (actor.linked) {
        if (actor.linked->inst!=actor.instance) return false;
        actor.linked->scene=scene;
    }
    unsigned position = scene->count++;
    scene->actors[position] = actor;
    if (!dispatch(&actor, EVENT_CREATE, 0)) {
        // Keep indices stable for the current phase. A failed spawn ends
        // the scene's caller, which owns both the slots and the ABI actors.
        actor.instance->active = false;
        return false;
    }
    actor.instance->createEventFired = true;
    return true;
}

bool native_create(const NativeActor *actors, unsigned count) {
    return dispatch_all(actors, count, EVENT_CREATE, 0);
}

static bool native_scene_alarms(const NativeScene *scene) {
    // Match Butterscotch Runner_step: visit alarm slots before instances.
    // An event may arm a later slot and have it decrement on the same tick.
    for (unsigned slot = 0; slot < GML_ALARM_COUNT; ++slot) {
        unsigned bit = 1u << slot;
        unsigned count = scene->count;
        for (unsigned i = 0; i < count; ++i) {
            Instance *inst = scene->actors[i].instance;
            if (!inst->active || inst->destroyed || !(inst->activeAlarmMask & bit) ||
                --inst->alarm[slot] != 0)
                continue;
            inst->alarm[slot] = -1;
            inst->activeAlarmMask &= ~bit;
            if (!dispatch(scene->actors + i, EVENT_ALARM, slot)) return false;
        }
    }
    return true;
}

bool native_alarms(const NativeActor *actors, unsigned count) {
    const NativeScene scene = {(NativeActor *)actors, count, count};
    return native_scene_alarms(&scene);
}

bool native_scene_step(const NativeScene *scene) {
    const NativeActor *actors = scene->actors;
    if (!dispatch_all(actors, scene->count, EVENT_STEP, STEP_BEGIN) ||
        !native_scene_alarms(scene) ||
        !dispatch_all(actors, scene->count, EVENT_STEP, STEP_NORMAL))
        return false;

    // Linear movement is the subset exercised by the boot controller.
    for (unsigned i = 0; i < scene->count; ++i) {
        Instance *inst = actors[i].instance;
        if (!inst->active || inst->destroyed) continue;
        inst->xprevious = inst->x;
        inst->yprevious = inst->y;
        inst->x += inst->hspeed;
        inst->y += inst->vspeed;
    }
    return native_collisions(scene) && dispatch_all(actors, scene->count, EVENT_STEP, STEP_END);
}

bool native_step(const NativeActor *actors, unsigned count) {
    const NativeScene scene = {(NativeActor *)actors, count, count};
    return native_scene_step(&scene);
}

bool native_draw(const NativeActor *actors, unsigned count) {
    return dispatch_all(actors, count, EVENT_DRAW, 0);
}
