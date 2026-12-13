// Native object adapter for the scalar parFloat event surface in Sonic 1.2.8.
#include "instance.h"
#include <math.h>
#include <limits.h>
#include <string.h>
#include "scalar.h"
extern double bridge_epsilon;
_Static_assert(sizeof(Slot)==16 && offsetof(Slot,kind)==12, "YYC slot layout");
extern unsigned native_event(int,int,int);
extern int native_parent(int), native_float_id(void);
extern void unexpected_call(void);
extern int probe_timer[2];
enum { DESTROY=30, SPRITE, IMAGE, X, Y, SX, SY, SIN };
typedef struct {
    void **methods;
    Instance inst;
    Slot timer, destroy;
    int parent;
    unsigned draws;
    bool display;
    float drawn_y;
} Actor;
extern void float_precreate(Actor *, void *), float_create(Actor *, void *),
    float_object(Actor *, void *), float_alarm(Actor *, void *), float_draw(Actor *, void *);

static Slot *lookup(Actor *a, int key) {
    if (key == probe_timer[1]) return &a->timer;
    if (key == DESTROY) return &a->destroy;
    unexpected_call();
    return NULL;
}
static void import_slot(Actor *a, int key) {
    RValue *v = IntRValueHashMap_findSlot(&a->inst.selfVars,key);
    Slot *s = lookup(a,key);
    if (!v) { *s = (Slot){.kind=5}; return; }
    if (v->type==RVALUE_BOOL) *s=(Slot){.kind=13,.real=v->int32};
    else if (v->type==RVALUE_REAL) *s=(Slot){.real=v->real};
    else unexpected_call();
}
static void export_slot(Actor *a,int key) {
    Slot *s=lookup(a,key);
    RValue *v=IntRValueHashMap_getOrInsertUndefined(&a->inst.selfVars,key);
    if (s->kind==13) *v=RValue_makeBool(s->real>0.5);
    else if (s->kind==0) *v=RValue_makeReal(s->real);
    else unexpected_call();
}
void inherited(Actor *a, void *other) {
    if (a->parent >= 0 || other != a) unexpected_call();
}
Slot *scalar_assign(Slot *dest, const Slot *source) {
    if (source->kind!=0 && source->kind!=13) unexpected_call();
    dest->kind=source->kind;
    dest->real=source->real;
    return dest;
}
SOFT double as_real(const Slot *s) {
    if (s->kind!=0 && s->kind!=13) unexpected_call();
    return s->real;
}
int scalar_truth(const Slot *s) { return as_real(s)>0.5; }
void destroy_self(Actor *a, void *other, int argc, void *argv) {
    if (other!=a || argc || argv) unexpected_call();
    a->inst.destroyed=true;
    a->inst.active=false;
}
void read_property(Actor *a,int id,int index,Slot *out,int one,int two) {
    if (index!=INT_MIN || one || two) unexpected_call();
    double value=0;
    switch(id) {
        case SPRITE: value=a->inst.spriteIndex; break;
        case IMAGE: value=a->inst.imageIndex; break;
        case X: value=a->inst.x; break;
        case Y: value=a->inst.y; break;
        case SX: value=a->inst.imageXscale; break;
        case SY: value=a->inst.imageYscale; break;
        default: unexpected_call();
    }
    *out=(Slot){.real=value};
}
SOFT int64_t to_index(double value) { return (int64_t)value; }
Slot *legacy_call(Actor *a, void *other, Slot *out, int argc,int id,Slot **args) {
    if (other!=a || argc!=1 || id!=SIN) unexpected_call();
    *out=(Slot){.real=sonic_unary(OP_SINE,as_real(args[0]),bridge_epsilon)};
    return out;
}
Slot *scalar_mul(Slot *a,const Slot *b) { a->real=as_real(a)*as_real(b); return a; }
Slot *scalar_plus(Slot *a,const Slot *b) { a->real=as_real(a)+as_real(b); return a; }
extern void begin_frame(void), end_frame(void);
extern void submit_sprite(int,int,float,float,float,float,float,unsigned,float);
SOFT void draw_sprite(Actor *a,int sprite,int frame,float x,float y,float sx,float sy,
                      float angle,int color,float alpha) {
    if (!a->display && (sprite!=a->inst.spriteIndex || frame!=(int)a->inst.imageIndex ||
        x!=a->inst.x || sx!=a->inst.imageXscale || sy!=a->inst.imageYscale ||
        angle!=0 || color!=0xffffff || alpha!=1)) unexpected_call();
    if (a->display) submit_sprite(sprite,frame,x,y,sx,sy,angle,color,alpha);
    a->drawn_y=y;
    a->draws++;
}
typedef void NativeEvent(Actor *,void *);
static void dispatch(Actor *a,int type) {
    NativeEvent *event = NULL;
    switch (native_event(a->inst.objectIndex,type,0)) {
        case 0x2120790: float_precreate(a,a); return;
        case 0x211fd10: event=float_create; break;
        case 0x2120008: event=float_object; break;
        case 0x21200cc: event=float_draw; break;
        case 0x211ff24: event=float_alarm; break;
        default: unexpected_call();
    }
    import_slot(a,probe_timer[1]);
    import_slot(a,DESTROY);
    event(a,a);
    export_slot(a,probe_timer[1]);
    export_slot(a,DESTROY);
}
int test_object(void) {
    void *methods[]={NULL,NULL,lookup,lookup};
    Actor a={.methods=methods,.parent=native_parent(native_float_id())};
    a.inst.objectIndex=native_float_id();
    a.inst.active=true;
    a.inst.spriteIndex=711;
    a.inst.imageIndex=3.75f;
    a.inst.x=9.75f; a.inst.y=-13.25f;
    a.inst.imageXscale=-1; a.inst.imageYscale=2;
    dispatch(&a,14);
    dispatch(&a,0);
    bool ok=a.timer.real==0 && a.destroy.kind==13 && a.destroy.real==1;
    double timer=0;
    for (unsigned frame=1; frame<=240; frame++) {
        dispatch(&a,3);
        dispatch(&a,8);
        timer+=0.1;
        float expected=(float)(a.inst.y+2.0*sin(timer));
        if (a.draws!=frame || a.drawn_y!=expected || a.timer.real!=timer) ok=false;
    }
    *IntRValueHashMap_findSlot(&a.inst.selfVars,DESTROY)=RValue_makeBool(false);
    dispatch(&a,2);
    ok=ok && a.inst.active && !a.inst.destroyed;
    *IntRValueHashMap_findSlot(&a.inst.selfVars,DESTROY)=RValue_makeBool(true);
    dispatch(&a,2);
    ok=ok && !a.inst.active && a.inst.destroyed;
    free(a.inst.selfVars.entries);
    return ok;
}

SOFT Slot *object_add(Slot *slot, double delta) {
    slot->real=as_real(slot)+delta;
    return slot;
}

int render_actor(int sprite,int ox,int oy,unsigned width,unsigned height) {
    void *methods[]={NULL,NULL,lookup,lookup};
    Actor a={.methods=methods,.parent=native_parent(native_float_id()),.display=true};
    a.inst.objectIndex=native_float_id();
    a.inst.spriteIndex=sprite;
    float scale=width<=440 && height<=244 ? 2.f : 1.f;
    a.inst.imageXscale=a.inst.imageYscale=scale;
    a.inst.x=480.f+(ox-width*0.5f)*scale;
    a.inst.y=272.f+(oy-height*0.5f)*scale;
    dispatch(&a,14);
    dispatch(&a,0);
    for (unsigned i=0;i<3;i++) {
        dispatch(&a,3);
        begin_frame();
        dispatch(&a,8);
        end_frame();
    }
    free(a.inst.selfVars.entries);
    return a.draws==3;
}
