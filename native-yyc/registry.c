#include "event_table.h"
#include "registry.inc"
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
static EventSlotMap slots;
static ResolvedEventTable resolved;

// An event address is a stable identifier for this exact ARM binary.
// Only audited addresses are bound to executable code by the standalone app.
unsigned native_event(int id,int type,int sub) {
    int code=ResolvedEventTable_lookup(&resolved,id,EventSlotMap_lookup(&slots,type,sub),NULL);
    return code < 0 ? 0 : (unsigned)code;
}
int native_float_id(void) { return FLOAT_ID; }
int native_parent(int id) { return objects[id].parent; }

int registry_init(void) {
    static DataWin data;
    size_t count=COUNT(objects)-1;
    data.objt.count=count;
    GameObject *go=data.objt.objects=calloc(count,sizeof(GameObject));
    ObjectEvent *events=calloc(COUNT(handlers),sizeof(ObjectEvent));
    EventAction *actions=calloc(COUNT(handlers),sizeof(EventAction));
    if (!go || !events || !actions) abort();
    for (unsigned id=0; id<count; id++) {
        go[id].parentId=objects[id].parent;
        for (unsigned k=objects[id].start; k<objects[id+1].start; k++) {
            ObjectEventList *list=&go[id].eventLists[handlers[k].type];
            if (!list->eventCount) list->events=events+k;
            list->eventCount++;
            events[k].eventSubtype=handlers[k].sub;
            events[k].actionCount=1;
            events[k].actions=actions+k;
            actions[k].codeId=handlers[k].address;
        }
    }
    EventSlotMap_build(&slots,&data);
    ResolvedEventTable_build(&resolved,&data,&slots);
    // Compare every resolved slot (including misses) with a direct walk of
    // the declarations. Check the owning parent as well as the handler.
    int ok=1;
    for (int type=0;type<OBJT_EVENT_TYPE_COUNT;type++) {
        for (int sub=0;sub<=slots.maxSubtypeByType[type];sub++) {
            int slot=EventSlotMap_lookup(&slots,type,sub);
            if (slot<0) continue;
            for (int id=0; id<(int)count; id++) {
                int owner=-1,expected=-1;
                for (int cur=id;cur>=0 && expected<0;cur=objects[cur].parent) {
                    for (int k=objects[cur].start;k<objects[cur+1].start;k++) {
                        if (handlers[k].type!=type || handlers[k].sub!=sub) continue;
                        expected=handlers[k].address;
                        owner=cur;
                        break;
                    }
                }
                int actual_owner;
                int actual=ResolvedEventTable_lookup(&resolved,id,slot,&actual_owner);
                if (actual!=expected || actual_owner!=owner) ok=0;
            }
        }
    }
    free(go); free(actions); free(events);
    data.objt.objects=NULL;
    return ok;
}
void registry_free(void) {
    ResolvedEventTable_free(&resolved);
    EventSlotMap_destroy(&slots);
}

#include "wrappers.inc"
extern uintptr_t probe_trace;
extern int64_t probe_owner;
extern void unexpected_call(void);
typedef struct {
    int owner,type,sub;
    unsigned calls;
} Chain;
static int binding(unsigned address) {
    size_t lo=0, hi=COUNT(bindings);
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (bindings[mid].address<address) lo=mid+1; else hi=mid;
    }
    return lo<COUNT(bindings) && bindings[lo].address==address ? (int)lo : -1;
}
static int resolve_chain(int start, int type, int sub, int *owner) {
    return ResolvedEventTable_lookup(&resolved,start,EventSlotMap_lookup(&slots,type,sub),owner);
}
static unsigned chain_length(int object,int type,int sub) {
    unsigned length=0;
    while(object>=0) {
        int owner,addr=resolve_chain(object,type,sub,&owner);
        if (addr<0) break;
        int idx=binding(addr);
        if (idx<0) return 0;
        length++;
        if (!bindings[idx].inherited) break;
        object=native_parent(owner);
    }
    return length;
}
void chain_inherited(Chain *state,void *other) {
    int owner,addr=resolve_chain(native_parent(state->owner),state->type,state->sub,&owner);
    if (addr<0) return;
    int idx=binding(addr);
    if (idx<0 || other!=state) unexpected_call();
    int previous=state->owner;
    state->owner=owner;
    state->calls++;
    bindings[idx].fn(state,other);
    state->owner=previous;
}
int test_chains(unsigned *entries,unsigned *invocations) {
    for (unsigned id=0;id+1<COUNT(objects);id++) {
        for (unsigned k=objects[id].start;k<objects[id+1].start;k++) {
            int idx=binding(handlers[k].address);
            if (idx<0) continue;
            unsigned expected=chain_length(id,handlers[k].type,handlers[k].sub);
            if (!expected) continue;
            Chain state={.owner=id,.type=handlers[k].type,.sub=handlers[k].sub,.calls=1};
            probe_owner=0;
            uintptr_t trace=probe_trace;
            bindings[idx].fn(&state,&state);
            if (state.calls!=expected || state.owner!=(int)id ||
                probe_owner!=(intptr_t)&state || probe_trace!=trace) return 0;
            ++*entries;
            *invocations+=state.calls;
        }
    }
    return *entries>0;
}
int object_for_step(unsigned address) {
    for (unsigned id=0;id+1<COUNT(objects);id++)
        for (unsigned k=objects[id].start;k<objects[id+1].start;k++)
            if (handlers[k].address==address && handlers[k].type==3 && !handlers[k].sub)
                return (int)id;
    return -1;
}
int check_game_objects(DataWin *dw) {
    if (dw->objt.count+1!=COUNT(objects)) return 0;
    for (unsigned id=0;id<dw->objt.count;id++) {
        GameObject *object=dw->objt.objects+id;
        if (object->parentId!=objects[id].parent && object->present) return 0;
        unsigned k=objects[id].start;
        for (int type=0;type<OBJT_EVENT_TYPE_COUNT;type++) {
            ObjectEventList *list=object->eventLists+type;
            for (unsigned i=0;i<list->eventCount;i++,k++) {
                ObjectEvent *event=list->events+i;
                if (k>=objects[id+1].start || type!=handlers[k].type ||
                    event->eventSubtype!=handlers[k].sub || event->actionCount!=1) return 0;
            }
        }
        if (k!=objects[id+1].start) return 0;
    }
    return 1;
}
