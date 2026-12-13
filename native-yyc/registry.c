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
#include "linked.h"
#include "linked_keys.inc"
#include <math.h>
#include <limits.h>
#include <stdio.h>
extern uint32_t boot_next_random(void);
extern void room_report(const char *);
typedef LinkedActor Chain;

// ARM32 code accesses the current global actor through a GOT cell. Event
// execution is synchronous on the game thread, including inherited events.
Chain *linked_global;
static void *contexts[32];
static unsigned context_count;
void linked_push(void *owner) {
    if (!owner || context_count>=COUNT(contexts)) unexpected_call();
    contexts[context_count++]=owner;
}
void linked_pop(unsigned count) {
    if (count>context_count) unexpected_call();
    while (count--) contexts[--context_count]=NULL;
}
int linked_rgb(unsigned r,unsigned g,unsigned b) {
    return (r&255)|((g&255)<<8)|((b&255)<<16);
}
SOFT Slot *linked_add(Slot *slot,double delta) {
    if (slot->kind!=0 && slot->kind!=13) unexpected_call();
    *slot=(Slot){.real=slot->real+delta};
    return slot;
}
void linked_self(Chain *a) {
    if (!a->draw) unexpected_call();
    if (a->inst->spriteIndex>=0) a->draw(a->inst);
}
SOFT void linked_sprite(Chain *a,int sprite,int frame,float x,float y) {
    if (!a->draw) unexpected_call();
    if (sprite<0) return;
    Instance command={.spriteIndex=sprite,.imageIndex=frame<0?a->inst->imageIndex:frame,
        .x=x,.y=y,.imageXscale=1,.imageYscale=1,.imageAlpha=1,.imageBlend=0xffffff};
    a->draw(&command);
}
static void check_command(const Instance *i) {
    if (!isfinite(i->x) || !isfinite(i->y) || !isfinite(i->imageIndex)) unexpected_call();
}

static Slot *linked_lookup(void *object,int key) {
    Chain *a=object;
    for (unsigned i=0;i<a->count;i++) if (a->slots[i].key==key) return &a->slots[i].slot;
    if (a->count>=COUNT(a->slots) || key<=0) unexpected_call();
    unsigned i=a->count++;
    a->slots[i].key=key;
    a->slots[i].slot=a->fixture ? (Slot){.real=1} : (Slot){.kind=5};
    return &a->slots[i].slot;
}

void linked_init(Chain *a,Instance *inst,const DataWin *dw) {
    static Slot *(*const methods[])(void *,int)={NULL,NULL,linked_lookup,linked_lookup};
    *a=(Chain){.methods=methods,.inst=inst,.game=dw};
}

void linked_clear(Chain *a) {
    for (unsigned i=0;i<a->count;i++) yyc_release(&a->slots[i].slot);
    a->count=0;
}

static double scalar(const Slot *s) {
    if ((s->kind!=0 && s->kind!=13) || !isfinite(s->real)) unexpected_call();
    return s->real;
}

#define FIELDS(X) X(x,x) X(y,y) X(layer,layer) X(depth,depth) X(sprite_index,spriteIndex) X(mask_index,maskIndex) \
    X(image_index,imageIndex) X(image_speed,imageSpeed) X(image_angle,imageAngle) \
    X(image_xscale,imageXscale) X(image_yscale,imageYscale) X(image_alpha,imageAlpha) \
    X(gravity,gravity) X(gravity_direction,gravityDirection) X(friction,friction) \
    X(timeline_index,timelineIndex) X(timeline_loop,timelineLoop) X(timeline_position,timelinePosition) \
    X(timeline_running,timelineRunning) X(timeline_speed,timelineSpeed) \
    X(path_index,pathIndex) X(path_position,pathPosition) X(xstart,xstart) X(ystart,ystart) X(xprevious,xprevious) X(yprevious,yprevious)

void linked_set(Chain *a,int key,int index,const Slot *in) {
    Instance *i=a->inst;
    double v=scalar(in);
    if (key==LK_alarm) {
        if ((unsigned)index>=GML_ALARM_COUNT) unexpected_call();
        i->alarm[index]=(int)v;
        if (i->alarm[index]>0) i->activeAlarmMask|=1u<<index;
        else i->activeAlarmMask&=~(1u<<index);
        return;
    }
    if (index!=INT_MIN) unexpected_call();
    switch (key) {
#define SET(k,f) case LK_##k: i->f=v; break;
        FIELDS(SET)
#undef SET
        case LK_visible:i->visible=v>0.5;break;
        case LK_solid:i->solid=v>0.5;break;
        case LK_persistent:i->persistent=v>0.5;break;
        case LK_image_blend:i->imageBlend=(uint32_t)(int64_t)v&0xffffff;break;
        case LK_speed: case LK_direction:
            if (key==LK_speed) i->speed=v;
            else i->direction=fmod(fmod(v,360)+360,360);
            i->hspeed=i->speed*cos(i->direction*M_PI/180);
            i->vspeed=-i->speed*sin(i->direction*M_PI/180);
            break;
        case LK_hspeed: case LK_vspeed:
            if (key==LK_hspeed) i->hspeed=v; else i->vspeed=v;
            i->speed=hypotf(i->hspeed,i->vspeed);
            if (i->speed) i->direction=fmod(360-atan2(i->vspeed,i->hspeed)*180/M_PI,360);
            break;
        default: unexpected_call();
    }
}

void linked_get(Chain *a,int key,int index,Slot *out,int one,int two) {
    Instance *i=a->inst;
    if (one || two || (key!=LK_alarm && index!=INT_MIN)) unexpected_call();
    double v=0;
    switch (key) {
#define GET(k,f) case LK_##k: v=i->f; break;
        FIELDS(GET)
        GET(visible,visible) GET(solid,solid) GET(persistent,persistent) GET(image_blend,imageBlend)
        GET(speed,speed) GET(direction,direction) GET(hspeed,hspeed) GET(vspeed,vspeed)
        GET(id,instanceId) GET(object_index,objectIndex)
#undef GET
        case LK_alarm:
            if ((unsigned)index>=GML_ALARM_COUNT) unexpected_call();
            v=i->alarm[index];break;
        case LK_bbox_left: case LK_bbox_top: case LK_bbox_right: case LK_bbox_bottom:
            v=linked_bbox(a,key); break;
        case LK_image_number: case LK_sprite_width: case LK_sprite_height:
            if ((unsigned)i->spriteIndex<a->game->sprt.count) {
                Sprite *s=a->game->sprt.sprites+i->spriteIndex;
                v=key==LK_image_number ? s->textureCount : key==LK_sprite_width ?
                    fabs(i->imageXscale)*s->width : fabs(i->imageYscale)*s->height;
            }
            break;
        default: unexpected_call();
    }
    yyc_release(out);
    *out=(Slot){.real=v};
}
#undef FIELDS

void linked_destroy(Chain *self,Chain *other,int argc,Slot **args) {
    if (argc) unexpected_call();
    self->inst->destroyed=true;
    self->inst->active=false;
}

// Only the inherited obj90sObject Create and Step use these three calls.
SOFT double linked_random(int64_t low,int64_t high) {
    if (low!=0 || high<0 || high>INT_MAX) unexpected_call();
    uint64_t bits=boot_next_random();
    bits|=(uint64_t)(boot_next_random()&0x7fffffffu)<<32;
    return bits%((uint32_t)high+1);
}
Slot *linked_max(Slot *out,int argc,Slot **args) {
    if (argc!=2) unexpected_call();
    *out=(Slot){.real=fmax(scalar(args[0]),scalar(args[1]))};
    return out;
}
static float wrap(float x,float extent,float margin) {
    if (x < -margin) return x+extent+2*margin;
    if (x > extent+margin) return x-extent-2*margin;
    return x;
}
Slot *linked_wrap(Chain *self,Chain *other,Slot *out,int argc,int function,Slot **args) {
    if (self!=other || function!=-1 || argc!=3) unexpected_call();
    float margin=scalar(args[2]);
    Instance *i=self->inst;
    if (scalar(args[0])) i->x=wrap(i->x,400,margin);
    if (scalar(args[1])) i->y=wrap(i->y,224,margin);
    yyc_release(out);
    return out;
}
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
static unsigned chain_length(int object,int type,int sub,const Chain *actor) {
    unsigned length=0,multiplicity=1;
    while(object>=0) {
        int owner,addr=resolve_chain(object,type,sub,&owner);
        if (addr<0) break;
        int idx=binding(addr);
        if (idx<0) return 0;
        if (actor && (((bindings[idx].requirements&1) && !actor->globals) ||
            ((bindings[idx].requirements&2) && !actor->draw) ||
            ((bindings[idx].requirements&4) && !actor->scene))) return 0;
        length+=multiplicity;
        multiplicity*=bindings[idx].inherited;
        if (!bindings[idx].inherited) break;
        object=native_parent(owner);
    }
    return length;
}
void chain_inherited(Chain *state,void *other) {
    int owner,addr=resolve_chain(native_parent(state->owner),state->type,state->sub,&owner);
    if (addr<0) return;
    int idx=binding(addr);
    if (idx<0 || !other) unexpected_call();
    int previous=state->owner;
    state->owner=owner;
    state->calls++;
    bindings[idx].fn(state,other);
    state->owner=previous;
}
bool linked_dispatch(Chain *a,int type,int sub) {
    return linked_dispatch_other(a,a,type,sub);
}
bool linked_dispatch_other(Chain *a,Chain *other,int type,int sub) {
    if (!a || !a->inst || !other || other->game!=a->game) return false;
    int id=a->inst->objectIndex,owner;
    int addr=resolve_chain(id,type,sub,&owner);
    if (addr<0) return true;
    if (!chain_length(id,type,sub,a)) return false;
    a->owner=owner;
    a->type=type;
    a->sub=sub;
    a->calls=1;
    Chain *saved=linked_global;
    linked_global=a->globals;
    unsigned depth=context_count;
    Chain *saved_self=a,*saved_other=other;
    linked_scope(&saved_self,&saved_other);
    bindings[binding(addr)].fn(a,other);
    linked_scope(&saved_self,&saved_other);
    linked_global=saved;
    return context_count==depth && saved_self==a && saved_other==other;
}

// Include one target per object in isolated tests of scene-dependent
// chains. No game instances, game globals or saves are changed here.
typedef struct {
    Chain actor;
    Instance instance;
} TestPeer;
static int run_chains(DataWin *dw,TestPeer *peers,NativeActor *actors) {
    unsigned entries=0,invocations=0;
    for (unsigned id=0;id+1<COUNT(objects);id++) {
        for (unsigned k=objects[id].start;k<objects[id+1].start;k++) {
            int type=handlers[k].type,sub=handlers[k].sub;
            unsigned expected=chain_length(id,type,sub,NULL);
            if (!expected) continue;
            Instance instance;
            if (!native_init_instance(&instance,dw,id,100001,0,0)) return 0;
            // The abstract menu parent gets its sprite from a concrete child.
            if (id==1479) instance.spriteIndex=dw->objt.objects[1483].spriteId;
            // rmSPZ1 objMakeCoasterStop reads its own authored instance ID.
            if (id==1411) instance.instanceId=104364;
            Chain state;
            linked_init(&state,&instance,dw);
            Chain globals;
            linked_init(&globals,&instance,dw);
            globals.fixture=state.fixture=true;
            state.globals=&globals;
            state.draw=check_command;
            NativeScene scene={actors,0,dw->objt.count+1};
            if (!chain_length(id,type,sub,&state)) {
                state.scene=&scene;
                actors[scene.count++]=(NativeActor){.instance=&instance,.linked=&state};
                for (unsigned j=0;j<dw->objt.count;j++) {
                    if (j==id || !dw->objt.objects[j].present) continue;
                    TestPeer *p=peers+j;
                    if (!native_init_instance(&p->instance,dw,j,110000+j,0,0)) return 0;
                    linked_init(&p->actor,&p->instance,dw);
                    p->actor.fixture=true;
                    p->actor.globals=&globals;
                    p->actor.scene=&scene;
                    p->actor.draw=check_command;
                    actors[scene.count++]=(NativeActor){.instance=&p->instance,.linked=&p->actor};
                }
            }

            *linked_lookup(&globals,LK_ViewWidth)=(Slot){.real=400};
            // Isolated ABI fixture. Missing scalar reads in these tests receive
            // one. Live actors instead keep the normal undefined value.

            probe_owner=0;
            uintptr_t trace=probe_trace;
            if (!linked_dispatch(&state,type,sub) || state.calls!=expected || state.owner!=(int)id ||
                probe_owner!=(intptr_t)&state || probe_trace!=trace) {
                char error[128];
                snprintf(error,sizeof error,"FAIL: object %u event %d/%d at %x, calls %u/%u\n",
                         id,type,sub,handlers[k].address,state.calls,expected);
                room_report(error);
                linked_clear(&state);
                linked_clear(&globals);
                for (unsigned j=1;j<scene.count;j++) linked_clear(actors[j].linked);
                return 0;
            }
            linked_clear(&state);
            linked_clear(&globals);
            for (unsigned j=1;j<scene.count;j++) linked_clear(actors[j].linked);
            entries++;
            invocations+=state.calls;
        }
    }
    char line[120];
    snprintf(line,sizeof line,"Scalar dispatch: %u complete chains, %u calls, %u bodies linked\n",
             entries,invocations,(unsigned)COUNT(bindings));
    room_report(line);
    return entries==LINKED_CHAINS && entries>0;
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

int test_chains(DataWin *dw) {
    TestPeer *peers=calloc(dw->objt.count,sizeof(*peers));
    NativeActor *actors=calloc(dw->objt.count+1,sizeof(*actors));
    int ok=peers && actors && run_chains(dw,peers,actors);
    free(actors);
    free(peers);
    return ok;
}
