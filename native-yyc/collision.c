// Shared numeric legacy calls and GameMaker sprite collisions.
#include "linked.h"
#include "linked_keys.inc"
#include <math.h>
#include <limits.h>
#include <string.h>

typedef LinkedActor Actor;
extern void unexpected_call(void);
extern void room_report(const char *);
extern int native_parent(int);
extern unsigned native_event(int,int,int);

// Bounds are half-open in world space. Keep the inverse transform for
// precise mask sampling only after the broad phase succeeds.
typedef struct {
    double l,t,r,b;
    const Sprite *sprite;
    double x,y,c,s,sx,sy;
    const uint8_t *bits;
} Box;

static Box bounds(Actor *a,double x,double y) {
    Instance *i=a->inst;
    int id=i->maskIndex>=0 ? i->maskIndex : i->spriteIndex;
    Box box={.l=x,.t=y,.r=x,.b=y};
    if ((unsigned)id>=a->game->sprt.count || !i->imageXscale || !i->imageYscale) return box;
    const Sprite *p=a->game->sprt.sprites+id;
    if (!p->present || p->marginLeft>p->marginRight || p->marginTop>p->marginBottom) return box;
    double angle=i->imageAngle*M_PI/180, c=cos(angle),s=sin(angle);
    if (fabs(c)<1e-12) c=0;
    if (fabs(s)<1e-12) s=0;
    double sx=i->imageXscale,sy=i->imageYscale;
    double u=(p->marginLeft-p->originX)*sx,v=(p->marginTop-p->originY)*sy;
    double w=(p->marginRight+1.-p->originX)*sx,h=(p->marginBottom+1.-p->originY)*sy;
    box=(Box){
        x+fmin(c*u,c*w)+fmin(s*v,s*h), y+fmin(c*v,c*h)-fmax(s*u,s*w),
        x+fmax(c*u,c*w)+fmax(s*v,s*h), y+fmax(c*v,c*h)-fmin(s*u,s*w),
        p,x,y,c,s,sx,sy,NULL
    };
    if (p->sepMasks==1 && p->maskCount && p->masks && isfinite(i->imageIndex)) {
        int frame=(int)fmod(floor(i->imageIndex),p->maskCount);
        if (frame<0) frame+=p->maskCount;
        box.bits=p->masks[frame];
    }
    return box;
}

double linked_bbox(Actor *a,int key) {
    Box b=bounds(a,a->inst->x,a->inst->y);
    return key==LK_bbox_left ? b.l : key==LK_bbox_top ? b.t :
        key==LK_bbox_right ? b.r-(b.r>b.l) : b.b-(b.b>b.t);
}

static bool detailed(Box b) {
    return b.bits || (b.sprite && b.sprite->sepMasks==2);
}

static bool sample(Box b,double x,double y) {
    if (!detailed(b)) return true;
    const Sprite *p=b.sprite;
    double dx=x-b.x,dy=y-b.y;
    double u=floor((dx*b.c-dy*b.s)/b.sx)+p->originX;
    double v=floor((dy*b.c+dx*b.s)/b.sy)+p->originY;
    if (u<p->marginLeft || u>p->marginRight || v<p->marginTop || v>p->marginBottom) return false;
    if (!b.bits) return true;
    unsigned col=(int)u-p->maskOffsetX,row=(int)v-p->maskOffsetY;
    return col<p->maskWidth && row<p->maskHeight &&
        (b.bits[row*((p->maskWidth+7)/8)+col/8] & (128u>>(col%8)));
}

static bool overlaps(Box a,Box b,bool precise) {
    double l=fmax(a.l,b.l),t=fmax(a.t,b.t),r=fmin(a.r,b.r),bottom=fmin(a.b,b.b);
    if (!(l<r && t<bottom)) return false;
    if (!precise || (!detailed(a) && !detailed(b))) return true;
    if (l<INT_MIN || t<INT_MIN || r>INT_MAX || bottom>INT_MAX) unexpected_call();
    for (double y=ceil(t-.5)+.5;y<bottom;y++)
        for (double x=ceil(l-.5)+.5;x<r;x++)
            if (sample(a,x,y) && sample(b,x,y)) return true;
    return false;
}

static bool active(Actor *a) {
    return a && a->inst && a->inst->active && !a->inst->destroyed;
}

bool native_collisions(const NativeScene *scene) {
    unsigned count=scene->count;
    for (unsigned i=0;i<count;i++) {
        Actor *a=scene->actors[i].linked;
        if (!active(a)) continue;
        int id=a->inst->objectIndex,k=id;
        while (k>=0 && !a->game->objt.objects[k].eventLists[4].eventCount) k=native_parent(k);
        if (k<0) continue;
        // Visit directed pairs. A reverse handler sees any movement or
        // destruction caused by the first handler. Spawns wait one tick.
        for (unsigned j=0;j<count && active(a);j++) {
            Actor *b=scene->actors[j].linked;
            if (b==a || !active(b)) continue;
            int sub=b->inst->objectIndex;
            while (sub>=0 && !native_event(id,4,sub)) sub=native_parent(sub);
            if (sub<0) continue;
            if (overlaps(bounds(a,a->inst->x,a->inst->y),bounds(b,b->inst->x,b->inst->y),true) &&
                !linked_dispatch_other(a,b,4,sub)) return false;
        }
    }
    return true;
}

SOFT double linked_abs(double value) { return fabs(value); }

int linked_exists(Actor *a,Actor *other,int id) {
    unsigned cursor=0;
    return id!=-5 && active(linked_target(a,other,id,&cursor));
}

static int integer(double v) {
    if (!(v>=INT_MIN && v<=INT_MAX)) unexpected_call();
    return (int)v;
}

static double query(Actor *a,Actor *other,int fn,const double *v) {
    bool rect=fn==LF_collision_rectangle,point=fn==LF_collision_point;
    bool distance=fn==LF_distance_to_object,nearest=fn==LF_instance_nearest;
    int pos=rect ? 4 : point ? 2 : 0;
    int id=fn==LF_place_empty ? -3 : integer(v[distance ? 0 : rect ? 4 : 2]);
    bool exclude=nearest ? false : (rect || point) ? v[pos+2]>.5 : true;
    bool precise=!(rect || point) || v[pos+1]>.5;
    Box src={0};
    if (rect) src=(Box){.l=fmin(v[0],v[2]),.t=fmin(v[1],v[3]),
                        .r=fmax(v[0],v[2])+1,.b=fmax(v[1],v[3])+1};
    else if (distance) src=bounds(a,a->inst->x,a->inst->y);
    else if (!nearest && !point) src=bounds(a,v[0],v[1]);
    double best=INFINITY,found=-4;
    Actor *b;
    unsigned cursor=0;
    while ((b=linked_target(a,other,id,&cursor))) {
        if (!active(b) || (exclude && b==a)) continue;
        Instance *i=b->inst;
        if (nearest) {
            double d=hypot(i->x-v[0],i->y-v[1]);
            if (d<best) best=d,found=i->instanceId;
            continue;
        }
        Box dst=bounds(b,i->x,i->y);
        if (distance) {
            double dx=fmax(0,fmax(src.l-dst.r,dst.l-src.r));
            double dy=fmax(0,fmax(src.t-dst.b,dst.t-src.b));
            best=fmin(best,hypot(dx,dy));
            continue;
        }
        bool hit=point ? v[0]>=dst.l && v[0]<dst.r && v[1]>=dst.t && v[1]<dst.b &&
                         (!precise || sample(dst,v[0],v[1])) : overlaps(src,dst,precise);
        if (hit) { found=i->instanceId; break; }
    }
    if (distance) return isfinite(best) ? best : -1;
    if (fn==LF_place_meeting) return found!=-4;
    if (fn==LF_place_empty) return found==-4;
    return found;
}

Slot *linked_legacy(Actor *a,Actor *other,Slot *out,int argc,int fn,Slot **args) {
    static const unsigned char arity[]={
        [LF_floor]=1,[LF_ceil]=1,[LF_round]=1,[LF_sin]=1,[LF_cos]=1,[LF_dsin]=1,[LF_dcos]=1,
        [LF_lerp]=3,[LF_clamp]=3,[LF_point_distance]=4,[LF_point_direction]=4,
        [LF_sprite_get_width]=1,[LF_sprite_get_height]=1,[LF_sprite_get_number]=1,
        [LF_sprite_get_xoffset]=1,[LF_sprite_get_yoffset]=1,
        [LF_place_meeting]=3,[LF_place_empty]=2,[LF_instance_place]=3,[LF_distance_to_object]=1,
        [LF_instance_nearest]=3,[LF_collision_point]=5,[LF_collision_rectangle]=7
    };
    if (fn<=0 || (unsigned)fn>=sizeof arity || argc!=arity[fn] || !argc) unexpected_call();
    double v[7]={0},result=0;
    for (int j=0;j<argc;j++) {
        int32_t n;
        switch (args[j]->kind&0xffffff) {
            case 0: case 13: v[j]=args[j]->real; break;
            case 7: case 10: memcpy(&n,&args[j]->real,4); v[j]=n; break;
            default: unexpected_call();
        }
        if (!isfinite(v[j])) unexpected_call();
    }
    switch (fn) {
        case LF_floor: result=floor(v[0]); break;
        case LF_ceil: result=ceil(v[0]); break;
        case LF_round: result=nearbyint(v[0]); break;
        case LF_sin: result=sonic_unary(OP_SINE,v[0],1e-5); break;
        case LF_cos: result=sonic_unary(OP_COSINE,v[0],1e-5); break;
        case LF_dsin: result=sin(v[0]*M_PI/180); break;
        case LF_dcos: result=cos(v[0]*M_PI/180); break;
        case LF_lerp: result=v[0]+(v[1]-v[0])*v[2]; break;
        case LF_clamp: result=fmax(v[1],fmin(v[0],v[2])); break;
        case LF_point_distance: result=hypot(v[2]-v[0],v[3]-v[1]); break;
        case LF_point_direction:
            if (v[0]!=v[2] || v[1]!=v[3])
                result=fmod(360+atan2(v[1]-v[3],v[2]-v[0])*180/M_PI,360);
            break;
        case LF_sprite_get_width: case LF_sprite_get_height: case LF_sprite_get_number:
        case LF_sprite_get_xoffset: case LF_sprite_get_yoffset: {
            unsigned id=integer(v[0]);
            if (id<a->game->sprt.count) {
                Sprite *p=a->game->sprt.sprites+id;
                if (fn==LF_sprite_get_width) result=p->width;
                if (fn==LF_sprite_get_height) result=p->height;
                if (fn==LF_sprite_get_number) result=p->textureCount;
                if (fn==LF_sprite_get_xoffset) result=p->originX;
                if (fn==LF_sprite_get_yoffset) result=p->originY;
            }
            break;
        }
        default: result=query(a,other,fn,v);
    }
    yyc_release(out);
    *out=(Slot){.real=result,.kind=(fn==LF_place_meeting || fn==LF_place_empty) ? 13 : 0};
    return out;
}

int test_collision(DataWin *game) {
    Instance glass,ball;
    Actor a,b;
    NativeActor nodes[]={{.instance=&glass,.linked=&a},{.instance=&ball,.linked=&b}};
    NativeScene scene={nodes,2,2};
    if (!native_init_instance(&glass,game,300,100001,0,0) ||
        !native_init_instance(&ball,game,299,100002,40,32)) return 0;
    linked_init(&a,&glass,game);
    linked_init(&b,&ball,game);
    a.scene=b.scene=&scene;
    Slot x={0},y={0},id={.real=299},out={0},*args[]={&x,&y,&id};
    bool ok=native_collisions(&scene) && !glass.destroyed &&
        !linked_legacy(&a,&a,&out,3,LF_place_meeting,args)->real;
    // Check mirroring, rotation, mask selection and inclusive query endpoints.
    glass.imageXscale=-1;
    ok=ok && linked_bbox(&a,LK_bbox_left)==-8 && linked_bbox(&a,LK_bbox_right)==-1;
    glass.imageXscale=1;
    glass.imageAngle=90;
    ok=ok && linked_bbox(&a,LK_bbox_top)==-8 && linked_bbox(&a,LK_bbox_right)==63;
    glass.imageAngle=0;
    ok=ok && query(&a,&a,LF_collision_rectangle,(double[]){0,0,7,63,299,1,1})==-4 &&
        query(&a,&a,LF_collision_point,(double[]){8,0,299,1,1})==ball.instanceId &&
        query(&a,&a,LF_instance_nearest,(double[]){0,0,299})==ball.instanceId &&
        query(&a,&a,LF_place_empty,(double[]){0,0})==1;
    ball.x=39;
    ok=ok && linked_legacy(&a,&a,&out,3,LF_instance_place,args)->real==ball.instanceId &&
        native_collisions(&scene) && glass.destroyed && !ball.destroyed;
    ok=ok && !linked_exists(&b,&b,300) && linked_exists(&b,&b,299);
    ball.active=false;
    ok=ok && !linked_exists(&b,&b,ball.instanceId);
    ball.active=true;
    linked_clear(&a);
    linked_clear(&b);
    if (!ok) {
        room_report("FAIL: glass and wrecking ball collision\n");
        return 0;
    }
    room_report("PASS: glass and wrecking ball contact, overlap, destruction and lookup\n");

    // The original platform alarm leaves State unchanged while the player
    // overlaps it. Once clear, it enters state 3 and stops movement.
    if (!native_init_instance(&glass,game,789,100001,0,0) ||
        !native_init_instance(&ball,game,105,100002,0,0)) return 0;
    Actor globals;
    linked_init(&globals,&glass,game);
    linked_init(&a,&glass,game);
    linked_init(&b,&ball,game);
    a.scene=b.scene=&scene;
    a.globals=b.globals=&globals;
    *globals.methods[3](&globals,LK_Character_1)=(Slot){.real=ball.instanceId};
    Slot *state=a.methods[3](&a,LK_State),*speed=a.methods[3](&a,LK_Speed);
    *state=(Slot){.real=2};
    *speed=(Slot){.real=4};
    Box mask=bounds(&b,0,0);
    ok=mask.bits && sample(mask,.5,.5) && linked_dispatch(&a,2,0) &&
        state->real==2 && speed->real==4;
    // Validate the packed MSB-first addressing independently of sprite art.
    uint8_t bits[]={0x40};
    Sprite synthetic={.marginRight=7,.maskWidth=8,.maskHeight=1};
    Box probe={.sprite=&synthetic,.c=1,.sx=1,.sy=1,.bits=bits};
    ok=ok && !sample(probe,.5,.5) && sample(probe,1.5,.5) && !sample(probe,2.5,.5);
    ball.x=100;
    ok=ok && linked_dispatch(&a,2,0) && state->real==3 && speed->real==0;
    linked_clear(&globals);
    linked_clear(&a);
    linked_clear(&b);
    room_report(ok ? "PASS: platform Alarm 0 tested both branches with the player mask\n" : "FAIL: platform alarm\n");
    return ok;
}
