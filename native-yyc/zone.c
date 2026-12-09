// Initial view of a GMS2 room's authored scenery, before Create/Step scripts.
#include "data_win.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

extern void submit_sprite(int,int,float,float,float,float,float,unsigned,float);
extern int draw_cell(int,float,float,float,float,float,float,unsigned,unsigned,unsigned);
extern void room_report(const char *);
extern void scene_rect(unsigned color);
enum { VIEW_W=400, VIEW_H=224, SCALE=2, LEFT=80, TOP=48 };

static int tiles(DataWin *dw,RoomLayer *layer,int camera_x,int camera_y,unsigned tick) {
    RoomLayerTilesData *map=layer->tilesData;
    if ((unsigned)map->backgroundIndex>=dw->bgnd.count) return -1;
    Background *set=dw->bgnd.backgrounds+map->backgroundIndex;
    int w=set->gms2TileWidth,h=set->gms2TileHeight,cols=set->gms2TileColumns;
    if (w<=0 || h<=0 || cols<=0) return -1;
    float x0=layer->xOffset-camera_x,y0=layer->yOffset-camera_y;
    int first_x=fmaxf(0,floorf(-x0/w)),first_y=fmaxf(0,floorf(-y0/h));
    int last_x=fminf(map->tilesX,ceilf((VIEW_W-x0)/w));
    int last_y=fminf(map->tilesY,ceilf((VIEW_H-y0)/h));
    int count=0;
    for (int y=first_y;y<last_y;y++) for (int x=first_x;x<last_x;x++) {
        unsigned cell=map->tileData[y*map->tilesX+x],index=cell&0x7ffff;
        if (!index || index>=set->gms2TileCount) continue;
        unsigned frames=set->gms2ItemsPerTileCount;
        if (frames && set->gms2TileIds)
            index=set->gms2TileIds[(size_t)index*frames+tick%frames];
        if (!index) continue;
        unsigned bx=set->gms2OutputBorderX,by=set->gms2OutputBorderY;
        unsigned u=(index%cols)*(w+2*bx)+bx,v=(index/cols)*(h+2*by)+by;
        if (!draw_cell(set->tpagIndex,LEFT+(x0+x*w)*SCALE,TOP+(y0+y*h)*SCALE,
                       w*SCALE,h*SCALE,w,h,u,v,cell)) return -1;
        count++;
    }
    return count;
}
static int sprites(DataWin *dw,RoomLayer *layer,int camera_x,int camera_y) {
    int count=0;
    RoomLayerAssetsData *assets=layer->assetsData;
    for (unsigned i=0;i<assets->spriteCount;i++) {
        SpriteInstance *a=assets->sprites+i;
        if ((unsigned)a->spriteIndex>=dw->sprt.count) continue;
        Sprite *s=dw->sprt.sprites+a->spriteIndex;
        float x=layer->xOffset+a->x-camera_x,y=layer->yOffset+a->y-camera_y;
        // Conservative bound also covers rotation, mirrored axes and off-sprite origins.
        float radius=fabsf(a->scaleX)*fmaxf(fabsf(s->originX),fabsf((float)s->width-s->originX))
                    +fabsf(a->scaleY)*fmaxf(fabsf(s->originY),fabsf((float)s->height-s->originY));
        if (x+radius<0 || y+radius<0 || x-radius>=VIEW_W || y-radius>=VIEW_H) continue;
        submit_sprite(a->spriteIndex,(int)floorf(a->frameIndex),LEFT+x*SCALE,TOP+y*SCALE,
                      a->scaleX*SCALE,a->scaleY*SCALE,a->rotation,a->color,(a->color>>24)/255.f);
        count++;
    }
    return count;
}
int zone_frame(DataWin *dw,Room *r,unsigned tick) {
    int cx=0,cy=0,found=0;
    for (unsigned i=0;i<r->gameObjectCount;i++) {
        RoomGameObject *a=r->gameObjects+i;
        if ((unsigned)a->objectDefinition>=dw->objt.count) return 0;
        if (!strcmp(dw->objt.objects[a->objectDefinition].name,"objStartPlace")) {
            cx=a->x-VIEW_W/2; cy=a->y-VIEW_H/2; found=1; break;
        }
    }
    if (!found) return 0;
    // The spawn is in midair. Center the preview on its first terrain chunk.
    for (unsigned i=0;i<r->layerCount;i++) {
        RoomLayer *l=r->layers+i;
        if (!l->tilesData || strcmp(l->name,"TilesRWZ")) continue;
        RoomLayerTilesData *map=l->tilesData;
        if ((unsigned)map->backgroundIndex>=dw->bgnd.count) return 0;
        Background *set=dw->bgnd.backgrounds+map->backgroundIndex;
        if (!set->gms2TileWidth || !set->gms2TileHeight) return 0;
        int tx=floorf((cx+VIEW_W/2-l->xOffset)/set->gms2TileWidth);
        int start=fmaxf(0,floorf((cy+VIEW_H/2-l->yOffset)/set->gms2TileHeight));
        if ((unsigned)tx>=map->tilesX) return 0;
        for (int ty=start;ty<(int)map->tilesY;ty++) {
            if (!(map->tileData[ty*map->tilesX+tx]&0x7ffff)) continue;
            cy=l->yOffset+ty*set->gms2TileHeight-VIEW_H/2;
            break;
        }
    }
    unsigned tile_count=0,asset_count=0;
    for (unsigned i=r->layerCount;i>0;i--) {
        RoomLayer *l=r->layers+i-1;
        if (i<r->layerCount && l->depth>r->layers[i].depth) return 0;
        if (!l->visible) continue;
        if (l->backgroundData && l->backgroundData->visible) {
            if (l->backgroundData->spriteIndex>=0) return 0;
            scene_rect(l->backgroundData->color);
        }
        if (l->tilesData) {
            int n=tiles(dw,l,cx,cy,tick);
            if (n<0) return 0;
            tile_count+=n;
        }
        if (l->assetsData) asset_count+=sprites(dw,l,cx,cy);
    }
    if (!tick) {
        char msg[128];
        snprintf(msg,sizeof(msg),"rmRWZ1 terrain below spawn at %d,%d: %u tile cells, %u asset sprites submitted\n",
                 cx,cy,tile_count,asset_count);room_report(msg);
    }
    return tile_count>0;
}
