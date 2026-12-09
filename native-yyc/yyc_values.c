#include "yyc_values.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

extern void unexpected_call(void);
typedef struct {
    const char *text;
    uint32_t refs;
    char bytes[];
} YYCString;

_Static_assert(sizeof(Slot) == 16 && offsetof(Slot, kind) == 12, "YYC value ABI");
_Static_assert(offsetof(YYCString, refs) == 4, "ARM32 string reference ABI");

static unsigned live_strings;

static YYCString *reference(const Slot *value) {
    YYCString *ref;
    memcpy(&ref, &value->real, sizeof(ref));
    if (!ref || !ref->refs) unexpected_call();
    return ref;
}

static unsigned kind(const Slot *value) {
    return value->kind & UINT32_C(0x00ffffff);
}

static Slot new_string(const char *first, const char *second) {
    size_t a = strlen(first), b = strlen(second);
    if (b > SIZE_MAX - sizeof(YYCString) - 1 ||
        a > SIZE_MAX - b - sizeof(YYCString) - 1) unexpected_call();
    YYCString *ref = malloc(sizeof(*ref) + a + b + 1);
    if (!ref) unexpected_call();
    ref->text = ref->bytes;
    ref->refs = 1;
    memcpy(ref->bytes, first, a);
    memcpy(ref->bytes + a, second, b + 1);
    Slot result = {.kind = 1};
    memcpy(&result.real, &ref, sizeof(ref));
    ++live_strings;
    return result;
}

Slot yyc_string_new(const char *text) {
    return new_string(text, "");
}

const char *yyc_string_text(const Slot *value) {
    if (kind(value) != 1) unexpected_call();
    return reference(value)->text;
}

void yyc_release(Slot *value) {
    switch (kind(value)) {
        case 1: {
            YYCString *ref = reference(value);
            if (--ref->refs == 0) {
                free(ref);
                --live_strings;
            }
            break;
        }
        case 0: case 5: case 7: case 13: case 0x00ffffff:
            break;
        default: unexpected_call();
    }
    *value = (Slot){.kind = 5};
}

// The compiled copy constructor has already transferred kind and flags.
void yyc_retain_copy(Slot *destination, const Slot *source) {
    YYCString *ref = reference(source);
    if (kind(source) != 1 || ref->refs == UINT32_MAX) unexpected_call();
    ++ref->refs;
    memcpy(&destination->real, &source->real, sizeof(destination->real));
}

Slot *yyc_assign(Slot *destination, const Slot *source) {
    if (destination == source) return destination;
    Slot copy = *source;
    if (kind(source) == 1) yyc_retain_copy(&copy, source);
    yyc_release(destination);
    *destination = copy;
    return destination;
}

Slot *yyc_concat(Slot *left, const Slot *right) {
    Slot result = new_string(yyc_string_text(left), yyc_string_text(right));
    yyc_release(left);
    *left = result;
    return left;
}

unsigned yyc_live_strings(void) {
    return live_strings;
}
