#ifndef STT_YYC_SCALAR_H
#define STT_YYC_SCALAR_H
#include <stdint.h>
typedef struct { double real; uint32_t flags, kind; } Slot;
#define SOFT __attribute__((pcs("aapcs")))
#include "unary.h"
#endif
