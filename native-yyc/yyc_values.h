#ifndef STT_YYC_VALUES_H
#define STT_YYC_VALUES_H
#include "scalar.h"

Slot yyc_string_new(const char *text);
const char *yyc_string_text(const Slot *value);
void yyc_retain_copy(Slot *destination, const Slot *source);
Slot *yyc_assign(Slot *destination, const Slot *source);
Slot *yyc_concat(Slot *left, const Slot *right);
void yyc_release(Slot *value);
unsigned yyc_live_strings(void);
#endif
