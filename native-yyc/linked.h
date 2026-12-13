#ifndef STT_LINKED_H
#define STT_LINKED_H
#include "lifecycle.h"
#include "yyc_values.h"

// Slot addresses must remain stable even when another lookup occurs.
typedef struct LinkedActor {
    Slot *(*const *methods)(void *,int);
    Instance *inst;
    const DataWin *game;
    unsigned count,calls;
    bool fixture;
    struct LinkedActor *globals;
    void (*draw)(const Instance *);
    int owner,type,sub;
    struct { int key; Slot slot; } slots[64];
} LinkedActor;

void linked_init(LinkedActor *,Instance *,const DataWin *);
bool linked_dispatch(LinkedActor *,int,int);
void linked_clear(LinkedActor *);
int test_chains(DataWin *);
#endif
