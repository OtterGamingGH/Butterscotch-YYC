#ifndef STT_YYC_LIFECYCLE_H
#define STT_YYC_LIFECYCLE_H

#include "instance.h"

typedef struct {
    unsigned address;
    void (*invoke)(void *actor);
} NativeBinding;

typedef struct {
    Instance *instance;
    void *abi_actor;
    const NativeBinding *bindings;
    unsigned binding_count;
    struct LinkedActor *linked;
} NativeActor;

typedef struct {
    NativeActor *actors;
    unsigned count;
    unsigned capacity;
} NativeScene;

bool native_init_instance(Instance *, const DataWin *, int object, uint32_t id, float x, float y);
bool native_init_placed(Instance *, const DataWin *, const RoomGameObject *);
bool native_stage_room(Instance *, unsigned capacity, const DataWin *, const Room *);
bool native_spawn(NativeScene *, NativeActor);
bool native_scene_step(const NativeScene *);

// The thunk keeps the original event's calling type separate from dispatch.
#define NATIVE_THUNK(event, ActorType) \
    static void invoke_##event(void *opaque) { \
        ActorType *actor = opaque; \
        event(actor, actor); \
    }
#define NATIVE_BIND(address, event) {address, invoke_##event}

bool native_create(const NativeActor *actors, unsigned count);
bool native_alarms(const NativeActor *actors, unsigned count);
bool native_step(const NativeActor *actors, unsigned count);
bool native_draw(const NativeActor *actors, unsigned count);

#endif
