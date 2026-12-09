#include "instance.h"
#include <psp2/io/fcntl.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    union { double real; int32_t integer; } number;
    uint32_t flags, kind;
} YYValue;

typedef struct {
    void **vtable;
    Instance instance;
    YYValue reference;
    unsigned lookups;
    int expected_key;
} Fixture;

int probe_timer[2] = {0, 17}, probe_index[2] = {0, 25};
uintptr_t probe_guard = 0x1234abcd, probe_trace = 0x76543210;
int64_t probe_owner;
static unsigned failures, comparisons;

static bool first_line = true;
static void report(const char *text) {
    int fd = sceIoOpen("ux0:data/stt-yyc-object.txt", SCE_O_WRONLY | SCE_O_CREAT | (first_line ? SCE_O_TRUNC : SCE_O_APPEND), 0666);
    if (fd >= 0) {
        first_line = false;
        sceIoWrite(fd, text, strlen(text));
        sceIoClose(fd);
    }
}
void unexpected_call(void) {
    char message[96];
    snprintf(message,sizeof(message),"FAIL: unexpected runtime dependency at %p\n",
             __builtin_return_address(0));
    report(message);
    abort();
}
static YYValue *original_lookup(Fixture *f, int key) {
    if (key != f->expected_key) unexpected_call();
    f->lookups++;
    return &f->reference;
}
static RValue *bridge_lookup(Fixture *f, int key) {
    if (key != f->expected_key) unexpected_call();
    f->lookups++;
    RValue *slot = IntRValueHashMap_findSlot(&f->instance.selfVars, key);
    if (!slot) unexpected_call();
    return slot;
}
// This event treats the returned slot as opaque until calling += double.
// Wider YYC support cannot assume that other events do the same.
__attribute__((pcs("aapcs"))) RValue *bs_add(RValue *slot, double delta) {
    if (slot->type == RVALUE_INT32)
        *slot = RValue_makeReal((double)slot->int32 + delta);
    else if (slot->type == RVALUE_REAL)
        slot->real += delta;
    else unexpected_call();
    return slot;
}
typedef void Event(Fixture *, void *);
extern Event float_original, float_bridge, tails_original, tails_bridge;

static void compare(Event *original, Event *bridge, int key, double increment, double seed, bool integer) {
    void *ref_vtable[] = {NULL, NULL, NULL, original_lookup};
    void *bs_vtable[] = {NULL, NULL, NULL, bridge_lookup};
    Fixture ref = {.vtable = ref_vtable, .expected_key = key};
    Fixture bs = {.vtable = bs_vtable, .expected_key = key};
    IntRValueHashMap *map = &bs.instance.selfVars;
    RValue *slot = IntRValueHashMap_getOrInsertUndefined(map, key);
    if (integer) {
        *slot = RValue_makeInt32((int32_t)seed);
        ref.reference.kind = 7;
        ref.reference.number.integer = (int32_t)seed;
    } else {
        *slot = RValue_makeReal(seed);
        ref.reference.number.real = seed;
    }
    const int neighbor = key + 8;
    *IntRValueHashMap_getOrInsertUndefined(map, neighbor) = RValue_makeInt32(-4321);
    double expected = seed;
    for (unsigned frame = 1; frame <= 240; frame++) {
        original(&ref, NULL);
        bool original_ok = probe_owner == (intptr_t)&ref && probe_trace == 0x76543210;
        bridge(&bs, NULL);
        RValue result = IntRValueHashMap_get(map, key);
        RValue guard = IntRValueHashMap_get(map, neighbor);
        expected += increment;
        comparisons++;
        if (!original_ok || probe_owner != (intptr_t)&bs || probe_trace != 0x76543210 ||
            ref.lookups != frame || bs.lookups != frame || ref.reference.kind != 0 ||
            result.type != RVALUE_REAL || memcmp(&expected, &result.real, 8) ||
            memcmp(&ref.reference.number.real, &result.real, 8) ||
            guard.type != RVALUE_INT32 || guard.int32 != -4321) {
            failures++;
            break;
        }
    }
    free(map->entries); // Only scalar test values exist.
}
extern int test_object(void), registry_init(void);
void room_report(const char *text) { report(text); }
extern int test_rooms(void);
extern int test_save_storage(void);
extern int test_math(void), test_lifts(void);
extern int test_chains(unsigned *,unsigned *);
extern void registry_free(void);
static int run_diagnostics(void) {
    failures=comparisons=0;
    report("Running Sonic YYC Step comparison\n");
    double seeds[] = {-1234.5, -0.0, 0.0, 0.5, 1.e-100, 1.e18,
                      -2147483648., -1., 0., 2147483647.};
    for (unsigned i = 0; i < sizeof(seeds)/sizeof(seeds[0]); ++i) {
        compare(float_original, float_bridge, probe_timer[1], 0.1, seeds[i], i >= 6);
        compare(tails_original, tails_bridge, probe_index[1], 0.14, seeds[i], i >= 6);
    }
    if (!registry_init()) failures++;
    else report("PASS: all declared and inherited handler addresses and owners\n");
    if (!test_object()) failures++;
    else report("PASS: parFloat lifecycle, 240 sprite commands and both alarm branches\n");
    unsigned entries=0, calls=0;
    if (!test_chains(&entries,&calls)) failures++;
    char coverage[100];
    snprintf(coverage,sizeof(coverage),"Wrapper test: %u event entries, %u native invocations\n",entries,calls);
    report(coverage);
    int math_cases=test_math();
    if (!math_cases) failures++;
    snprintf(coverage,sizeof(coverage),"Unary math: %d scalar reference comparisons passed\n",math_cases);
    report(coverage);
    int lift_cases=test_lifts();
    if (!lift_cases) failures++;
    snprintf(coverage,sizeof(coverage),"Robotnik Winter lifts: %d motion steps passed\n",lift_cases);
    report(coverage);
    if (!test_rooms()) failures++;
    if (!test_save_storage()) { report("FAIL: standalone save file services\n"); failures++; }
    registry_free();
    char summary[128];
    snprintf(summary, sizeof(summary), "%s: %u frame comparisons, %u mismatches\n",
             failures ? "FAIL" : "PASS", comparisons, failures);
    report(summary);
    return failures != 0;
}
extern int run_title_menu(void);
int main(void) {
    FILE *automatic=fopen("ux0:data/stt-yyc-diagnostics.flag","rb");
    if (automatic) {
        fclose(automatic);
        return run_diagnostics();
    }
    if (!registry_init()) { report("FAIL: unable to initialize the native event registry\n"); return 1; }
    int action=run_title_menu();
    registry_free();
    if (action>0) return run_diagnostics();
    return action<0;
}
void platformLog(logType type, const char *format, va_list args) {
    (void)type;
    char message[256];
    vsnprintf(message, sizeof(message), format, args);
    report(message);
}
