#ifndef STT_YYC_BOOT_H
#define STT_YYC_BOOT_H

#include "instance.h"

int startup_route(DataWin *, const Room *, int *);
int startup_boot_object(DataWin *, const Room *, Room *, unsigned seed, int language,
                        Instance *output);
int startup_boot_skip(DataWin *, const Room *, Room *, int *);
int startup_title_prompt(DataWin *, const Room *, Instance *);
int startup_prologue_skip(DataWin *, Room *, int *);
#endif
