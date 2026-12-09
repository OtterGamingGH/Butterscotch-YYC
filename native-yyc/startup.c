#include "instance.h"
#include "scalar.h"
#include "lifecycle.h"

enum { RING_FRAME = 40, RING_RATE = 41 };
typedef struct {
    Slot *(*const *methods)(void *, int);
    Instance instance;
    Slot frame;
    Slot rate;
} RingInstance;

extern unsigned native_event(int object, int event, int subtype);
extern void unexpected_call(void);
extern void ring_create(RingInstance *, RingInstance *);
extern void ring_step(RingInstance *, RingInstance *);
extern double bridge_epsilon;
static RingInstance *ring_context;

NATIVE_THUNK(ring_create, RingInstance)
NATIVE_THUNK(ring_step, RingInstance)
static const NativeBinding ring_bindings[] = {
    NATIVE_BIND(0x20f7b78, ring_create),
    NATIVE_BIND(0x20f7ccc, ring_step),
};


// These handlers only use real and undefined values. Other types must go
// through the managed YYC value bridge once it is available.
static Slot *ring_slot(void *opaque, int key) {
    RingInstance *ring = opaque;
    if (key == RING_FRAME) return &ring->frame;
    if (key == RING_RATE) return &ring->rate;
    unexpected_call();
    return NULL;
}

void ring_push(RingInstance *ring) {
    if (ring_context) unexpected_call();
    ring_context = ring;
}

void ring_pop(int count) {
    if (!ring_context || count != 1) unexpected_call();
    ring_context = NULL;
}

Slot *ring_subtract(Slot *left, const Slot *right) {
    if (left->kind || right->kind) unexpected_call();
    left->real -= right->real;
    return left;
}

void ring_release_value(Slot *value) {
    if (value->kind != 0 && value->kind != 5) unexpected_call();
}

int test_startup_ring(DataWin *game, const Room *room) {
    const RoomGameObject *placement = NULL;
    for (unsigned i = 0; i < room->gameObjectCount; ++i) {
        const RoomGameObject *candidate = room->gameObjects + i;
        if ((unsigned)candidate->objectDefinition >= game->objt.count) return 0;
        const GameObject *object = game->objt.objects + candidate->objectDefinition;
        if (object->name && strcmp(object->name, "objImageSpeedRing") == 0) {
            placement = candidate;
            break;
        }
    }
    if (!placement || placement->creationCode != -1 || placement->preCreateCode != -1)
        return 0;

    int object = placement->objectDefinition;
    if (native_event(object, 0, 0) != 0x20f7b78 || native_event(object, 3, 1) != 0x20f7ccc)
        return 0;

    Slot *(*const methods[])(void *, int) = {NULL, NULL, ring_slot, ring_slot};
    RingInstance ring = {
        .methods = methods,
        .instance = {
            .objectIndex = object, .instanceId = placement->instanceID,
            .x = placement->x, .y = placement->y, .active = true
        },
        .frame = {.kind = 5}, .rate = {.kind = 5}
    };
    IntRValueHashMap *values = &ring.instance.selfVars;
    const NativeActor actor = {&ring.instance, &ring, ring_bindings, 2};
    if (!native_create(&actor, 1)) return 0;
    *IntRValueHashMap_getOrInsertUndefined(values, RING_FRAME) = RValue_makeReal(ring.frame.real);
    *IntRValueHashMap_getOrInsertUndefined(values, RING_RATE) = RValue_makeReal(ring.rate.real);

    // Independent scalar reference for the two branches in the original event.
    const double rate = 0x1.1111111111111p-2;
    double expected = 0;
    int passed = !ring.frame.kind && !ring.rate.kind &&
                 ring.frame.real == expected && ring.rate.real == rate;
    for (unsigned tick = 0; passed && tick < 240; ++tick) {
        ring.frame.real = IntRValueHashMap_get(values, RING_FRAME).real;
        ring.rate.real = IntRValueHashMap_get(values, RING_RATE).real;
        if (!native_step(&actor, 1)) {
            passed = 0;
            break;
        }
        *IntRValueHashMap_findSlot(values, RING_FRAME) = RValue_makeReal(ring.frame.real);
        expected = expected < (8.0 - rate) - bridge_epsilon ? expected + rate : 0.0;
        passed = !ring_context && !ring.frame.kind && ring.frame.real == expected &&
                 ring.rate.real == rate;
    }
    free(values->entries);
    return passed;
}
