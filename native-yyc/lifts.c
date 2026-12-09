#include "instance.h"
#include "scalar.h"
#include <math.h>
extern void unexpected_call(void);
extern double bridge_epsilon;
extern unsigned native_event(int,int,int);
extern int object_for_step(unsigned);
typedef struct {
    void **vtable;
    Instance instance;
    Slot angle,speed;
    unsigned depth,reads,writes;
} Lift;
static Lift *context;
extern void rwz_lift(Lift *,Lift *),rwz_circle(Lift *,Lift *);
static Slot *read_speed(Lift *self,int key) {
    if (key!=39) unexpected_call();
    self->reads++;
    return &self->speed;
}
static Slot *write_angle(Lift *self,int key) {
    if (key!=38) unexpected_call();
    self->writes++;
    return &self->angle;
}
void lift_push(Lift *self) {
    if (context || self->depth) unexpected_call();
    context=self;
    self->depth++;
}
void lift_pop(int n) {
    if (!context || n!=1 || context->depth!=1) unexpected_call();
    context->depth--;
    context=NULL;
}
Slot *lift_sub(Slot *a,const Slot *b) {
    if (!context || a->kind || b->kind) unexpected_call();
    a->real-=b->real;
    return a;
}
SOFT int lift_compare(const Slot *a,const Slot *b,double eps,int mode) {
    if (mode!=1 || a->kind || b->kind) unexpected_call();
    double delta=a->real-b->real;
    return fabs(delta)<=eps ? 0 : (delta<0 ? -1 : 1);
}
Slot *lift_add_int(Slot *a,int value) {
    if (a->kind) unexpected_call();
    a->real+=value;
    return a;
}
int test_lifts(void) {
    unsigned cases=0;
    void *methods[]={NULL,NULL,read_speed,write_angle};
    unsigned events[]={0x20f99f4,0x1bd1edc};
    double speeds[]={0.0,1e-5,0.0000100001,2.5,-1.25,361.0};
    for (unsigned kind=0;kind<2;kind++) {
        int id=object_for_step(events[kind]);
        if (id<0 || native_event(id,3,0)!=events[kind]) return 0;
        for (unsigned j=0;j<sizeof(speeds)/sizeof(speeds[0]);j++) {
            Lift lift={.vtable=methods};
            lift.instance.objectIndex=id;
            IntRValueHashMap *map=&lift.instance.selfVars;
            *IntRValueHashMap_getOrInsertUndefined(map,38)=RValue_makeReal(0);
            *IntRValueHashMap_getOrInsertUndefined(map,39)=RValue_makeReal(speeds[j]);
            double expected=0;
            unsigned writes=0;
            for (unsigned frame=1;frame<=240;frame++) {
                lift.angle.real=IntRValueHashMap_get(map,38).real;
                lift.speed.real=IntRValueHashMap_get(map,39).real;
                if (kind) rwz_circle(&lift,&lift); else rwz_lift(&lift,&lift);
                *IntRValueHashMap_findSlot(map,38)=RValue_makeReal(lift.angle.real);
                expected-=speeds[j];
                writes++;
                if (expected < -bridge_epsilon) { expected+=360; writes++; }
                if (lift.angle.real!=expected || lift.depth || context ||
                    lift.reads!=frame || lift.writes!=writes) return 0;
                cases++;
            }
            free(map->entries);
        }
    }
    return cases;
}
