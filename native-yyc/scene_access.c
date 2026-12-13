// GameMaker scalar selectors and ARM32 SWithIterator for the pinned runner.
#include "linked.h"
#include "linked_keys.inc"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

extern void unexpected_call(void);
extern int native_parent(int);
extern void room_report(const char *);
extern void linked_get(LinkedActor *,int,int,Slot *,int,int);
extern void linked_set(LinkedActor *,int,int,const Slot *);

typedef LinkedActor Actor;
typedef struct {
    Actor *self, *other;
    Actor **items, **cursor;
} With;
_Static_assert(sizeof(With)==16 && offsetof(With,items)==8, "SWithIterator ARM32 ABI");

// No actor storage is reclaimed during an event. A snapshot holds pointers
// to the linked actors and excludes later spawns, including nested loops.
static Actor *current,*partner;
// Only release snapshots created here. Some generated cleanup paths inline
// the iterator destructor and call YYFree on the third field directly.
typedef struct Snapshot {
    struct Snapshot *next;
    Actor *items[];
} Snapshot;
static Snapshot *snapshots;

void linked_free(void *items) {
    if (!items) return;
    Snapshot **p=&snapshots;
    while (*p && (*p)->items!=items) p=&(*p)->next;
    if (!*p) unexpected_call();
    Snapshot *node=*p;
    *p=node->next;
    free(node);
}
void linked_scope(Actor **self,Actor **other) {
    Actor *a=current,*b=partner;
    current=*self;
    partner=*other;
    *self=a;
    *other=b;
}

static int selector(const Slot *value) {
    switch (value->kind & 0xffffff) {
        case 0: case 13:
            if (isfinite(value->real) && value->real>=INT_MIN && value->real<=INT_MAX)
                return (int)value->real;
            break;
        case 7: case 10: {
            int32_t id;
            memcpy(&id,&value->real,sizeof id);
            return id;
        }
        case 5: return -4;
    }
    unexpected_call();
    return -4;
}

static bool live(const Actor *a) {
    return a && a->inst && a->inst->active && !a->inst->destroyed;
}

static bool matches(const Actor *a,int id) {
    if (!live(a)) return false;
    if (id==-3) return true;
    if (id>=100000) return a->inst->instanceId==(uint32_t)id;
    if (id<0) return false;
    for (int k=a->inst->objectIndex;k>=0;k=native_parent(k))
        if (k==id) return true;
    return false;
}

Actor *linked_target(Actor *self,Actor *other,int id,unsigned *index) {
    if (id<0 && id!=-3) {
        if ((*index)++) return NULL;
        if (id==-1) return self;
        if (id==-2) return other;
        if (id==-5) return self->globals;
        return NULL;
    }
    const NativeScene *scene=self->scene;
    if (!scene || scene->count>scene->capacity) unexpected_call();
    while (*index<scene->count) {
        Actor *a=scene->actors[(*index)++].linked;
        if (matches(a,id)) return a;
    }
    return NULL;
}

int linked_next(With *it,Actor **self,Actor **other) {
    while (it->cursor!=it->items) {
        Actor *a=*--it->cursor;
        if (!live(a) && a!=it->self->globals) continue;
        *self=current=a;
        *other=partner=it->self;
        return 1;
    }
    return 0;
}

int linked_with(With *it,Actor **self,Actor **other,const Slot *value) {
    *it=(With){.self=*self,.other=*other};
    int id=selector(value);
    unsigned index=0,count=0;
    while (linked_target(*self,*other,id,&index)) count++;
    if (!count) return 0;
    if (count>(SIZE_MAX-sizeof(Snapshot))/sizeof(Actor *)) unexpected_call();
    Snapshot *node=malloc(sizeof(*node)+count*sizeof(Actor *));
    if (!node) unexpected_call();
    node->next=snapshots;
    snapshots=node;
    it->items=node->items;
    index=0;
    it->cursor=it->items;
    for (unsigned i=0;i<count;++i) *it->cursor++=linked_target(*self,*other,id,&index);
    return linked_next(it,self,other) ? (int)count : 0;
}

With *linked_drop(With *it) {
    linked_free(it->items);
    it->items=it->cursor=NULL;
    return it;
}

void linked_end(With *it,Actor **self,Actor **other) {
    *self=current=it->self;
    *other=partner=it->other;
    linked_drop(it);
}

// A read selects the first live match. A write through an object selector
// visits all matching instances. Reference-counted strings use YYC ownership.
static bool builtin(int key) { return key>0 && key<=LK_bbox_bottom; }

int linked_read(int id,int key,int index,Slot *out,int one,int two) {
    unsigned pos=0;
    Actor *a=linked_target(current,partner,id,&pos);
    if (!a) { yyc_release(out); return 0; }
    if (builtin(key)) linked_get(a,key,index,out,one,two);
    else {
        if (index!=INT_MIN || one || two) unexpected_call();
        yyc_assign(out,a->methods[2](a,key));
    }
    return out->kind!=5;
}
int linked_read_ref(const Slot *id,int key,int index,Slot *out,int one,int two) {
    return linked_read(selector(id),key,index,out,one,two);
}
int linked_checked(int id,int key,int index,Slot *out) {
    if (!linked_read(id,key,index,out,0,0)) unexpected_call();
    return 1;
}
int linked_checked_ref(const Slot *id,int key,int index,Slot *out) {
    return linked_checked(selector(id),key,index,out);
}
int linked_write(int id,int key,int index,const Slot *value) {
    unsigned pos=0;
    Actor *a;
    int found=0;
    while ((a=linked_target(current,partner,id,&pos))) {
        if (builtin(key)) linked_set(a,key,index,value);
        else {
            if (index!=INT_MIN) unexpected_call();
            yyc_assign(a->methods[3](a,key),value);
        }
        found=1;
    }
    return found;
}
int linked_write_ref(const Slot *id,int key,int index,const Slot *value) {
    return linked_write(selector(id),key,index,value);
}

// Exercise real compiler-generated loops and indexed room variable calls
// with live, disabled and destroyed targets. The test owns every instance.
int test_scene_access(DataWin *dw) {
    const int objects[]={15,105,105,105,547,1204,1204,1482,1483,40,49,49,1482};
    enum { N=sizeof(objects)/sizeof(objects[0]) };
    Actor *a=calloc(N,sizeof(*a));
    Instance *inst=calloc(N,sizeof(*inst));
    NativeActor nodes[N];
    NativeScene scene={nodes,N,N};
    int ok=0;
    unsigned strings=yyc_live_strings();
    Actor *saved=current,*saved_other=partner;
    With outer={0},inner={0};
    Slot text={.kind=5},copy={.kind=5};
#define CHECK(condition) do { if (!(condition)) { \
    char msg[100]; snprintf(msg,sizeof msg,"FAIL: scene access check at line %d\n",__LINE__); \
    room_report(msg); goto done; } } while (0)
    CHECK(a && inst && !snapshots);
    for (unsigned i=0;i<N;i++) {
        CHECK(native_init_instance(inst+i,dw,objects[i],100010+i,0,0));
        linked_init(a+i,inst+i,dw);
        a[i].scene=&scene;
        nodes[i]=(NativeActor){.instance=inst+i,.linked=a+i};
    }
    inst[3].active=false;
    // objADZ_MoonLauncherDown Alarm 0 uses with(par_character).
    *a->methods[3](a,LK_SaveRoll)=(Slot){.real=1};
    CHECK(linked_dispatch_other(a,a+4,2,0));
    CHECK(a->methods[2](a,LK_SaveRoll)->real==0);
    CHECK(a[1].methods[2](a+1,LK_Action)->real==5);
    CHECK(a[2].methods[2](a+2,LK_Action)->real==5);
    CHECK(a[3].methods[2](a+3,LK_Action)->kind==5 && !snapshots);
    room_report("PASS: launcher Alarm 0 updated two characters and skipped an inactive instance\n");

    // objRWZBackgroundMain Alarm 0 and 1 address objParallax by object ID.
    *a[5].methods[3](a+5,LK_absolute_y)=(Slot){.real=420};
    *a[6].methods[3](a+6,LK_absolute_y)=(Slot){.real=81};
    CHECK(linked_dispatch(a+4,2,0));
    CHECK(a[5].methods[2](a+5,LK_absolute_y)->real==320);
    CHECK(a[6].methods[2](a+6,LK_absolute_y)->real==320);
    inst[6].destroyed=true;
    CHECK(linked_dispatch(a+4,2,1));
    CHECK(a[5].methods[2](a+5,LK_absolute_y)->real==420);
    CHECK(a[6].methods[2](a+6,LK_absolute_y)->real==320);
    room_report("PASS: Robotnik Winter alarms read and updated live parallax targets\n");

    inst[10].vspeed=inst[11].vspeed=3;
    CHECK(linked_dispatch(a+9,2,3));
    CHECK(!inst[10].vspeed && !inst[11].vspeed);
    room_report("PASS: Final Background alarm stopped both scrolling actors\n");

    Actor *self=current=a,*other=partner=a+4;
    scene.count=N-1;
    Slot parent={.real=1479},previous={.real=-2},none={.real=-4};
    CHECK(linked_with(&outer,&self,&other,&parent)==2 && self==a+8 && other==a);
    CHECK(linked_with(&inner,&self,&other,&previous)==1 && self==a && other==a+8);
    linked_end(&inner,&self,&other);
    CHECK(self==a+8 && other==a);
    // A later spawn is first visible to the next loop.
    scene.count=N;
    CHECK(linked_next(&outer,&self,&other) && self==a+7);
    CHECK(!linked_next(&outer,&self,&other));
    linked_end(&outer,&self,&other);
    CHECK(linked_with(&outer,&self,&other,&parent)==3 && self==a+12);
    inst[7].destroyed=true;
    CHECK(linked_next(&outer,&self,&other) && self==a+8);
    CHECK(!linked_next(&outer,&self,&other));
    linked_end(&outer,&self,&other);
    CHECK(self==a && other==a+4 && !snapshots);
    CHECK(!linked_with(&inner,&self,&other,&none));
    linked_end(&inner,&self,&other);
    Slot all={.real=-3};
    CHECK(linked_with(&outer,&self,&other,&all)==N-3);
    linked_end(&outer,&self,&other);
    Slot exact={.real=100011},x={.real=77};
    CHECK(linked_write_ref(&exact,LK_x,INT_MIN,&x));
    CHECK(inst[1].x==77 && inst[2].x==0);
    CHECK(linked_write(-2,LK_alarm,3,&x) && inst[4].alarm[3]==77 && (inst[4].activeAlarmMask&8));
    text=yyc_string_new("scene");
    CHECK(linked_write(105,LK_Action,INT_MIN,&text));
    yyc_release(&text);
    CHECK(linked_read_ref(&exact,LK_Action,INT_MIN,&copy,0,0));
    CHECK(!strcmp(yyc_string_text(&copy),"scene"));
    CHECK(!linked_read(100099,LK_Action,INT_MIN,&copy,0,0) && copy.kind==5);
    CHECK(!linked_write(-4,LK_x,INT_MIN,&x));
    ok=1;
done:
    linked_drop(&inner);
    linked_drop(&outer);
    current=saved;
    partner=saved_other;
    yyc_release(&copy);
    yyc_release(&text);
    if (a) for (unsigned i=0;i<N;i++) linked_clear(a+i);
    free(a);
    free(inst);
    if (yyc_live_strings()!=strings || snapshots) return 0;
    if (ok) room_report("PASS: nested with, inherited targets, scope restoration, IDs, alarm and string ownership\n");
    return ok;
#undef CHECK
}
