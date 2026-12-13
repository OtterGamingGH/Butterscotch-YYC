// External STT3 texture pages for the native YYC renderer test.
#include "boot.h"
#include "lz4.h"
#include <vita2d.h>
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <math.h>
#include <stdatomic.h>
#include <string.h>
enum { PAGES=28, BLOCK=512*1024 };
typedef struct { uint32_t width,height,format,offset,size; } Page;
typedef struct {
    vita2d_texture texture;
    void *base;
    SceUID memory;
} Atlas;
static Atlas atlas[PAGES];
static Page pages[PAGES];
static FILE *file;
static DataWin *game;
static unsigned draws;
static int failed;
static const uint32_t clear_color=0xff1a1510;
extern void room_report(const char *);
extern int render_actor(int sprite,int origin_x,int origin_y,unsigned width,unsigned height);
static void release_page(Atlas *a) {
    if (a->base) sceGxmUnmapMemory(a->base);
    if (a->memory>=0) sceKernelFreeMemBlock(a->memory);
    a->base=NULL;
    a->memory=-1;
}
static int load_page(FILE *f,const Page *p,Atlas *a) {
    if (p->width<8 || p->width>2048 || p->width!=p->height ||
        (p->width&(p->width-1)) || p->format<1 || p->format>3) return 0;
    unsigned pixels=p->width*p->height;
    unsigned bytes=pixels*(p->format==2 ? 2 : 1)+(p->format==3 ? 1024 : 0);
    unsigned alloc=(bytes+4095)&~4095u;
    a->memory=sceKernelAllocMemBlock("YYC atlas",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,alloc,NULL);
    void *base=NULL;
    if (a->memory<0 || sceKernelGetMemBlockBase(a->memory,&base)<0 ||
        sceGxmMapMemory(base,alloc,SCE_GXM_MEMORY_ATTRIB_READ)<0) return 0;
    a->base=base;
    if (fseek(f,p->offset,SEEK_SET)) return 0;
    char *block=malloc(BLOCK);
    if (!block) return 0;
    unsigned left=p->size;
    int ok=1;
    for (unsigned pos=0;ok && pos<bytes;pos+=BLOCK) {
        unsigned n=bytes-pos>BLOCK ? BLOCK : bytes-pos,compressed;
        char *dest=(char*)base+pos;
        ok=left>=4 && fread(&compressed,4,1,f)==1 && compressed<=n;
        if (!ok) break;
        unsigned stored=compressed ? compressed : n;
        ok=stored<=left-4 && fread(compressed ? block : dest,1,stored,f)==stored;
        if (ok && compressed) ok=LZ4_decompress_safe(block,dest,stored,n)==(int)n;
        if (ok) left-=4+stored;
    }
    free(block);
    if (!ok || left) return 0;
    SceGxmTexture *t=&a->texture.gxm_tex;
    if (p->format==1)
        ok=sceGxmTextureInitSwizzled(t,base,SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR,p->width,p->height,1)>=0;
    else {
        SceGxmTextureFormat fmt=p->format==2 ? SCE_GXM_TEXTURE_FORMAT_U4U4U4U4_RGBA : SCE_GXM_TEXTURE_FORMAT_P8_ABGR;
        ok=sceGxmTextureInitLinear(t,base,fmt,p->width,p->height,1)>=0;
        if (ok && p->format==3) ok=sceGxmTextureSetPalette(t,(char*)base+pixels)>=0;
    }
    return ok && sceGxmTextureSetMinFilter(t,SCE_GXM_TEXTURE_FILTER_POINT)>=0 &&
        sceGxmTextureSetMagFilter(t,SCE_GXM_TEXTURE_FILTER_POINT)>=0;
}
// A page stays mapped until the scene's final GPU fence.
static const TexturePageItem *get_frame(int sprite,int frame) {
    if ((unsigned)sprite>=game->sprt.count) return NULL;
    const Sprite *s=game->sprt.sprites+sprite;
    if (!s->textureCount) return NULL;
    frame%= (int)s->textureCount;
    if (frame<0) frame+=s->textureCount;
    int index=s->tpagIndices[frame];
    if ((unsigned)index>=game->tpag.count) return NULL;
    const TexturePageItem *t=game->tpag.items+index;
    int page=t->texturePageId;
    if ((unsigned)page>=PAGES || !t->sourceWidth || !t->sourceHeight ||
        t->sourceX+t->sourceWidth>pages[page].width ||
        t->sourceY+t->sourceHeight>pages[page].height) return NULL;
    if (!atlas[page].base && !load_page(file,pages+page,atlas+page)) {
        release_page(atlas+page);
        return NULL;
    }
    return t;
}
void submit_sprite(int id,int frame,float x,float y,float sx,float sy,
                   float angle,unsigned color,float alpha) {
    const TexturePageItem *t=get_frame(id,frame);
    if (!t) { failed=1; return; }
    const Sprite *s=game->sprt.sprites+id;
    const Page *p=pages+t->texturePageId;
    if (angle==0 && (color&0xffffff)==0xffffff && alpha==1) {
        vita2d_draw_texture_part_scale(&atlas[t->texturePageId].texture,
            x+((float)t->targetX-s->originX)*sx,y+((float)t->targetY-s->originY)*sy,
            t->sourceX,t->sourceY,t->sourceWidth,t->sourceHeight,
            sx*t->targetWidth/t->sourceWidth,sy*t->targetHeight/t->sourceHeight);
        draws++;
        return;
    }
    float rad=-angle*0.01745329252f;
    float c=cosf(rad),sn=sinf(rad);
    vita2d_texture_vertex *v=vita2d_pool_memalign(4*sizeof(*v),8);
    if (!v) { failed=1; return; }
    for (unsigned i=0;i<4;i++) {
        unsigned right=i&1,bottom=i>>1;
        float dx=((float)t->targetX-s->originX+right*t->targetWidth)*sx;
        float dy=((float)t->targetY-s->originY+bottom*t->targetHeight)*sy;
        v[i]=(vita2d_texture_vertex){x+dx*c-dy*sn,y+dx*sn+dy*c,0.5f,
            (t->sourceX+right*t->sourceWidth)/(float)p->width,
            (t->sourceY+bottom*t->sourceHeight)/(float)p->height};
    }
    unsigned opacity=(unsigned)(fminf(1,fmaxf(0,alpha))*255+0.5f);
    vita2d_draw_array_textured(&atlas[t->texturePageId].texture,SCE_GXM_PRIMITIVE_TRIANGLE_STRIP,
                               v,4,(color&0xffffff)|(opacity<<24));
    draws++;
}
void begin_frame(void) {
    // vita2d reuses its temporary vertex pool at the next start.
    vita2d_wait_rendering_done();
    vita2d_start_drawing();
    vita2d_clear_screen();
}
void end_frame(void) {
    vita2d_end_drawing();
    vita2d_swap_buffers();
}
// The original menu shader replaces palette column zero with a selected
// column. Cache the tiny affected regions without changing shared atlases.
static vita2d_texture *variants;
static unsigned char populated[2][128];

static unsigned menu_pixel(const TexturePageItem *t,unsigned x,unsigned y) {
    unsigned id=t->texturePageId;
    const Page *p=pages+id;
    const unsigned char *base=atlas[id].base;
    unsigned n=(t->sourceY+y)*p->width+t->sourceX+x;
    if (p->format==3)
        return ((const unsigned *)(base+p->width*p->height))[base[n]];
    if (p->format==2) {
        unsigned v=((const uint16_t *)base)[n];
        return ((v>>12) | ((v>>8&15)<<8) | ((v>>4&15)<<16) | ((v&15)<<24))*17u;
    }
    failed=1;
    return 0;
}

static void menu_blit(int id,int frame,float x,float y,float sx,float sy,int palette) {
    if (!palette || (id!=2485 && id!=2170)) {
        submit_sprite(id,frame,x,y,sx,sy,0,0xffffff,1);
        return;
    }
    int slot=id==2485 ? 126+frame : frame;
    const TexturePageItem *src=get_frame(id,frame);
    const TexturePageItem *map=get_frame(id==2485 ? 2488 : 2173,0);
    if (!src || !map || (unsigned)slot>=128 || palette<1 || palette>2 ||
        palette>=map->sourceWidth || src->sourceWidth>16 || src->sourceHeight>24) {
        failed=1;
        return;
    }
    if (!variants) {
        variants=vita2d_create_empty_texture(512,256);
        if (!variants) {failed=1;return;}
        vita2d_texture_set_filters(variants,SCE_GXM_TEXTURE_FILTER_POINT,SCE_GXM_TEXTURE_FILTER_POINT);
    }
    int u=(slot%32)*16,v=((slot/32)+(palette-1)*4)*24;
    if (!populated[palette-1][slot]) {
        unsigned *pixels=vita2d_texture_get_datap(variants);
        unsigned stride=vita2d_texture_get_stride(variants)/4;
        for (unsigned j=0;j<src->sourceHeight;++j) for (unsigned i=0;i<src->sourceWidth;++i) {
            unsigned pixel=menu_pixel(src,i,j);
            for (unsigned k=0;k<map->sourceHeight;++k)
                if (pixel==menu_pixel(map,0,k)) {pixel=menu_pixel(map,palette,k);break;}
            pixels[(v+j)*stride+u+i]=pixel;
        }
        populated[palette-1][slot]=1;
    }
    const Sprite *s=game->sprt.sprites+id;
    vita2d_draw_texture_part_scale(variants,x+((float)src->targetX-s->originX)*sx,
        y+((float)src->targetY-s->originY)*sy,u,v,src->sourceWidth,src->sourceHeight,
        sx*src->targetWidth/src->sourceWidth,sy*src->targetHeight/src->sourceHeight);
    ++draws;
}

static void description_panel(const MenuCommand *c,float x,float y) {
    if (c->sx<16 || c->sy<16) return;
    float dx[]={0,8,c->sx-8,c->sx},dy[]={0,8,c->sy-8,c->sy};
    for (int j=0;j<3;++j) for (int i=0;i<3;++i)
        submit_sprite(c->sprite,j*3+i,x+2*dx[i],y+2*dy[j],
                      (dx[i+1]-dx[i])/4,(dy[j+1]-dy[j])/4,0,0xffffff,1);
}

static void menu_label(const MenuCommand *c,float x,float y) {
    int step=c->font==2172 ? 17 : c->font==2171 ? 10 : 14;
    x-=c->align*step*strlen(c->text);
    float start=x;
    for (const char *p=c->text;*p;++p) {
        if (*p==' ') {
            if (c->wrap && x-start+2*step*(1+strcspn(p+1," "))>2*c->wrap) {
                x=start;
                y+=2*c->line_height;
            } else x+=2*step;
            continue;
        }
        int glyph=c->font==2172 ? *p-'a'+31 : *p=='!' ? 2 : *p=='.' ? 4 : *p-'A'+23;
        if (glyph<0 || (unsigned)c->font>=game->sprt.count ||
            (unsigned)glyph>=game->sprt.sprites[c->font].textureCount) {failed=1;return;}
        menu_blit(c->font,glyph,x,y,2,2,c->palette);
        x+=step*2;
    }
}

static void unload_scene(void) {
    vita2d_wait_rendering_done();
    if (variants) vita2d_free_texture(variants);
    variants=NULL;
    memset(populated,0,sizeof(populated));
    for (unsigned i=0;i<PAGES;i++) release_page(atlas+i);
}
void scene_rect(unsigned color) {
    vita2d_draw_rectangle(80,48,800,448,color);
}
int draw_cell(int index,float x,float y,float dw,float dh,float w,float h,
              unsigned u,unsigned v,unsigned flags) {
    if ((unsigned)index>=game->tpag.count) return 0;
    const TexturePageItem *t=game->tpag.items+index;
    int page=t->texturePageId;
    if ((unsigned)page>=PAGES || u+w>t->targetWidth || v+h>t->targetHeight ||
        t->targetX || t->targetY || t->sourceWidth!=t->targetWidth ||
        t->sourceHeight!=t->targetHeight) return 0;
    if (!atlas[page].base && !load_page(file,pages+page,atlas+page)) return 0;
    u+=t->sourceX; v+=t->sourceY;
    if (!(flags&0x70000000)) {
        vita2d_draw_texture_part_scale(&atlas[page].texture,x,y,u,v,w,h,dw/w,dh/h);
        return 1;
    }
    vita2d_texture_vertex *vertices=vita2d_pool_memalign(4*sizeof(*vertices),8);
    if (!vertices) return 0;
    for (unsigned i=0;i<4;i++) {
        unsigned right=i&1,bottom=i>>1,s=right,b=bottom;
        if (flags&0x40000000) { s=bottom; b=1-right; }
        if (flags&0x10000000) s=1-s;
        if (flags&0x20000000) b=1-b;
        vertices[i]=(vita2d_texture_vertex){x+right*dw,y+bottom*dh,0.5f,
            (u+s*w)/pages[page].width,(v+b*h)/pages[page].height};
    }
    vita2d_draw_array_textured(&atlas[page].texture,SCE_GXM_PRIMITIVE_TRIANGLE_STRIP,vertices,4,0xffffffff);
    return 1;
}
extern int zone_frame(DataWin *,Room *,unsigned);
static int check_display(const char *capture_path) {
    vita2d_wait_rendering_done();
    sceDisplayWaitVblankStart();
    SceDisplayFrameBuf fb={.size=sizeof(fb)};
    if (sceDisplayGetFrameBuf(&fb,SCE_DISPLAY_SETBUF_IMMEDIATE)<0 || !fb.base ||
        fb.width!=960 || fb.height!=544 || fb.pitch<fb.width) return 0;
    const uint32_t *pixels=fb.base;
    unsigned drawn=0,clear=0;
    for (unsigned y=0;y<fb.height;y++)
        for (unsigned x=0;x<fb.width;x++) {
            if (pixels[y*fb.pitch+x]==clear_color) clear++; else drawn++;
        }
    FILE *capture=fopen("ux0:data/stt-yyc-capture.flag","rb");
    if (capture) {
        fclose(capture);
        FILE *out=fopen(capture_path,"wb");
        if (out) {
            for (unsigned y=0;y<fb.height;y++) fwrite(pixels+y*fb.pitch,4,fb.width,out);
            fclose(out);
        }
    }
    return clear>1000 && drawn>1000;
}
static int layer_has_instance(const RoomLayer *layer, uint32_t id) {
    const RoomLayerInstancesData *instances=layer->instancesData;
    if (!layer->visible || !instances) return 0;
    for (unsigned i=0;i<instances->instanceCount;i++)
        if (instances->instanceIds[i]==id) return 1;
    return 0;
}

static int render_boot_layers(Room *room, const Instance *actor, unsigned frames, const char *path) {
    if (!room->payloadLoaded || !room->width || !room->height) return 0;
    unsigned before=draws, layers=0;
    for (unsigned i=0;i<room->layerCount;i++) {
        const RoomLayer *layer=room->layers+i;
        const RoomLayerBackgroundData *bg=layer->backgroundData;
        if (i && layer->depth<room->layers[i-1].depth) return 0;
        if (!layer->visible || !bg || !bg->visible || bg->spriteIndex<0) continue;
        if (bg->hTiled || bg->vTiled || bg->stretch ||
            !get_frame(bg->spriteIndex,(int)bg->firstFrame)) return 0;
        layers++;
    }

    if (actor && (!actor->visible || !get_frame(actor->spriteIndex,(int)actor->imageIndex))) return 0;
    float scale=fminf(960.f/room->width,544.f/room->height);
    float left=(960-scale*room->width)*0.5f,top=(544-scale*room->height)*0.5f;
    for (unsigned frame=0;!failed && frame<frames;frame++) {
        begin_frame();
        for (unsigned i=room->layerCount;i>0;i--) {
            const RoomLayer *layer=room->layers+i-1;
            const RoomLayerBackgroundData *bg=layer->backgroundData;
            if (actor && layer_has_instance(layer,actor->instanceId))
                submit_sprite(actor->spriteIndex,(int)actor->imageIndex,
                              left+scale*actor->x,top+scale*actor->y,scale*actor->imageXscale,
                              scale*actor->imageYscale,actor->imageAngle,actor->imageBlend,actor->imageAlpha);
            if (!layer->visible || !bg || !bg->visible || bg->spriteIndex<0) continue;
            submit_sprite(bg->spriteIndex,(int)bg->firstFrame,
                          left+scale*layer->xOffset,top+scale*layer->yOffset,scale,scale,
                          0,bg->color,(bg->color>>24)/255.f);
        }
        end_frame();
    }
    return !failed && layers==2 && draws-before==(layers+(actor!=NULL))*frames && check_display(path);
}

static int open_renderer(DataWin *dw) {
    game=dw;
    file=fopen("ux0:data/stt-yyc/assets/atlases.bin","rb");
    if (!file) return 0;
    uint32_t header[2];
    int ok=fread(header,sizeof(header),1,file)==1 && header[0]==0x33545453 &&
           header[1]==PAGES && fread(pages,sizeof(pages),1,file)==1;
    if (!ok || vita2d_init()<0) { fclose(file); return 0; }
    vita2d_set_vblank_wait(0);
    vita2d_set_clear_color(clear_color);
    for (unsigned i=0;i<PAGES;i++) atlas[i].memory=-1;
    return 1;
}

static void close_renderer(void) {
    unload_scene();
    vita2d_fini();
    fclose(file);
}

static int render_winter_frame(DataWin *dw,Room *room,unsigned frame) {
    begin_frame();
    int ok=zone_frame(dw,room,frame);
    // Keep edge tiles inside the 400x224 view.
    vita2d_draw_rectangle(0,0,960,48,clear_color);
    vita2d_draw_rectangle(0,496,960,48,clear_color);
    vita2d_draw_rectangle(0,48,80,448,clear_color);
    vita2d_draw_rectangle(880,48,80,448,clear_color);
    end_frame();
    return ok;
}

static int render_title_prompt(const Room *room, const Instance *prompt) {
    float scale=fminf(960.f/room->width,544.f/room->height);
    float left=(960-scale*room->width)*0.5f, top=(544-scale*room->height)*0.5f;
    unsigned before=draws;
    for (unsigned frame=0; frame<3; ++frame) {
        begin_frame();
        submit_sprite(prompt->spriteIndex,(int)prompt->imageIndex,
                      left+scale*prompt->x,top+scale*prompt->y,
                      scale*prompt->imageXscale,scale*prompt->imageYscale,
                      prompt->imageAngle,prompt->imageBlend,prompt->imageAlpha);
        end_frame();
    }
    return !failed && draws-before==3 && check_display("ux0:data/stt-yyc-title-prompt.rgba");
}

static int run_original_menu(int sample);
int test_graphics(DataWin *dw, int boot_index, int title_index, const Instance *prompt) {
    if (!open_renderer(dw)) return 0;
    int ok=1;
    for (unsigned i=0;i<PAGES && ok;i++) {
        ok=load_page(file,pages+i,atlas+i);
        release_page(atlas+i);
    }
    room_report("Atlas validation complete\n");
    unsigned id=0;
    while (id<dw->sprt.count && (!dw->sprt.sprites[id].name ||
           strcmp(dw->sprt.sprites[id].name,"sprMainTitle"))) id++;
    if (ok && id<dw->sprt.count) {
        const Sprite *s=dw->sprt.sprites+id;
        ok=get_frame(id,0) && render_actor(id,s->originX,s->originY,s->width,s->height) && check_display("ux0:data/stt-yyc-frame.rgba");
    } else ok=0;
    unload_scene();
    unsigned idx=(unsigned)boot_index;
    if (idx>=dw->room.count) ok=0;
    if (ok) {
        Room *room=dw->room.rooms+idx;
        DataWin_loadRoomPayload(dw,idx);
        ok=render_boot_layers(room,NULL,3,"ux0:data/stt-yyc-frame.rgba");
        DataWin_freeRoomPayload(room);
        unload_scene();
        if (ok) room_report("PASS: native YYC Draw and authored rmBootUp background composition\n");
    }
    if (ok) {
        unsigned first=(unsigned)dw->gen8.roomOrder[0];
        Room *room=dw->room.rooms+idx;
        DataWin_loadRoomPayload(dw,first);
        DataWin_loadRoomPayload(dw,idx);
        Instance cartridge;
        ok=startup_boot_object(dw,dw->room.rooms+first,room,0,0,&cartridge) &&
           render_boot_layers(room,&cartridge,3,"ux0:data/stt-yyc-boot-alarm.rgba");
        DataWin_freeRoomPayload(dw->room.rooms+first);
        DataWin_freeRoomPayload(room);
        unload_scene();
        if (ok) room_report("PASS: sceGxm rendered the cartridge and layers after both native boot alarms\n");
    }
    if (ok && (unsigned)title_index<dw->room.count) {
        const Room *title=dw->room.rooms+title_index;
        ok=title->width && title->height && render_title_prompt(title,prompt);
        unload_scene();
        if (ok) room_report("PASS: GXM rendered the original objTSmenu Press Start draw command\n");
    }
    idx=0;
    while (idx<dw->room.count && (!dw->room.rooms[idx].present ||
           strcmp(dw->room.rooms[idx].name,"rmRWZ1"))) idx++;
    if (idx==dw->room.count) ok=0;
    if (ok) {
        Room *r=dw->room.rooms+idx;
        DataWin_loadRoomPayload(dw,idx);
        ok=r->payloadLoaded;
        for (unsigned frame=0;ok && frame<3;frame++) ok=render_winter_frame(dw,r,frame);
        ok=ok && !failed && check_display("ux0:data/stt-yyc-zone.rgba");
        DataWin_freeRoomPayload(r);
        unload_scene();
        if (ok) room_report("PASS: Robotnik Winter authored scenery and display readback\n");
    }
    if (ok) {
        ok=run_original_menu(1)==0;
        room_report(ok ? "PASS: rendered title, mode select and main game frames\n" :
                         "FAIL: GXM menu frames\n");
    }
    vita2d_fini();
    fclose(file);
    return ok && !failed;
}

typedef enum { BOOT_SCENE, WINTER_SCENE, DIAGNOSTICS, QUIT, MENU_COUNT } MenuItem;
static const char *const options[] = {
    "Boot scene", "Robotnik Winter preview", "Run diagnostics", "Exit"
};

static int find_sprite(const char *name) {
    for (unsigned id=0;id<game->sprt.count;id++)
        if (game->sprt.sprites[id].name && !strcmp(game->sprt.sprites[id].name,name)) return id;
    return -1;
}

static int find_room(const char *name) {
    for (unsigned id=0;id<game->room.count;id++)
        if (game->room.rooms[id].present && !strcmp(game->room.rooms[id].name,name)) return id;
    return -1;
}

static const Font *menu_font(void) {
    for (unsigned i=0;i<game->font.count;i++)
        if (game->font.fonts[i].name && !strcmp(game->font.fonts[i].name,"fnt"))
            return game->font.fonts+i;
    return NULL;
}

static int draw_menu_text(const Font *font,const char *label,int x,int y,int scale) {
    int index=font->tpagIndex;
    if ((unsigned)index>=game->tpag.count) return 0;
    const TexturePageItem *tp=game->tpag.items+index;
    int page=tp->texturePageId;
    if ((unsigned)page>=PAGES) return 0;
    if (!atlas[page].base && !load_page(file,pages+page,atlas+page)) {
        release_page(atlas+page);
        return 0;
    }
    for (const unsigned char *c=(const unsigned char *)label;*c;c++) {
        const FontGlyph *g=*c<128 ? font->glyphLUT[*c] : NULL;
        if (!g || g->sourceX+g->sourceWidth>tp->sourceWidth ||
            g->sourceY+g->sourceHeight>tp->sourceHeight) return 0;
        if (g->sourceWidth && g->sourceHeight)
            vita2d_draw_texture_part_scale(&atlas[page].texture,x+g->offset*scale,y,
                tp->sourceX+g->sourceX,tp->sourceY+g->sourceY,
                g->sourceWidth,g->sourceHeight,scale,scale);
        x+=g->shift*scale;
    }
    return 1;
}

// The title and menu share the game's 400 by 224 camera.
// Preserve press edges across texture loads and slow display swaps.
static SceUID input_thread=-1;
static atomic_uint input_write,input_read,input_stop;
static unsigned input_queue[32],last_buttons;
static unsigned read_edges(void) {
    SceCtrlData pad={0};
    if (sceCtrlPeekBufferPositive(0,&pad,1)<=0) return 0;
    unsigned edge=pad.buttons & ~last_buttons;
    last_buttons=pad.buttons;
    return edge;
}

static int read_controller(SceSize size,void *arg) {
    while (!atomic_load(&input_stop)) {
        unsigned edge=read_edges();
        unsigned pos=atomic_load(&input_write);
        if (edge && pos-atomic_load(&input_read)<32) {
            input_queue[pos%32]=edge;
            atomic_store(&input_write,pos+1);
        }
        sceKernelDelayThread(8000);
    }
    return 0;
}

static void start_controller(void) {
    last_buttons=0;
    atomic_store(&input_stop,0);
    atomic_store(&input_write,0);
    atomic_store(&input_read,0);
    input_thread=sceKernelCreateThread("Menu controls",read_controller,0x10000100,16384,0,0,NULL);
    if (input_thread>=0 && sceKernelStartThread(input_thread,0,NULL)<0) {
        sceKernelDeleteThread(input_thread);
        input_thread=-1;
    }
}

static void stop_controller(void) {
    if (input_thread<0) return;
    atomic_store(&input_stop,1);
    sceKernelWaitThreadEnd(input_thread,NULL,NULL);
    sceKernelDeleteThread(input_thread);
    input_thread=-1;
}
static int sampling;
static int capture_menu;
static int poll_menu(void) {
    unsigned edge=0,pos=atomic_load(&input_read);
    if (input_thread<0) edge=read_edges();
    else if (pos!=atomic_load(&input_write)) {
        edge=input_queue[pos%32];
        atomic_store(&input_read,pos+1);
    }
    if (edge&SCE_CTRL_SELECT) return -1;
    return !!(edge&SCE_CTRL_CROSS) | (!!(edge&SCE_CTRL_START)<<1) |
        (!!(edge&SCE_CTRL_UP)<<2) | (!!(edge&SCE_CTRL_DOWN)<<3) | (!!(edge&SCE_CTRL_CIRCLE)<<4);
}

static void room_sprites(const Room *room,const Instance *placed,unsigned tick) {
    for (unsigned i=room->layerCount;i>0;--i) {
        const RoomLayer *l=room->layers+i-1;
        if (!l->visible) continue;
        const RoomLayerBackgroundData *bg=l->backgroundData;
        if (bg && bg->visible && (unsigned)bg->spriteIndex<game->sprt.count) {
            const Sprite *s=game->sprt.sprites+bg->spriteIndex;
            if (!s->width || !s->height) continue;
            float dx=l->xOffset+l->hSpeed*tick,dy=l->yOffset+l->vSpeed*tick;
            float sx=bg->stretch || (bg->hTiled && s->width==1) ? 400.f/s->width : 1;
            float sy=bg->stretch ? 224.f/s->height : 1;
            float w=s->width*sx,h=s->height*sy;
            if (bg->hTiled) dx-=ceilf(dx/w)*w;
            if (bg->vTiled) dy-=ceilf(dy/h)*h;
            for (float y=dy;y<224;y+=h) {
                for (float x=dx;x<400;x+=w) {
                    submit_sprite(bg->spriteIndex,(int)bg->firstFrame,80+2*x,48+2*y,
                                  2*sx,2*sy,0,bg->color,(bg->color>>24)/255.f);
                    if (!bg->hTiled) break;
                }
                if (!bg->vTiled) break;
            }
        }
        if (l->assetsData) for (unsigned n=0;n<l->assetsData->spriteCount;++n) {
            const SpriteInstance *a=l->assetsData->sprites+n;
            if (a->spriteIndex<0) continue;
            submit_sprite(a->spriteIndex,(int)a->frameIndex,80+2*(l->xOffset+a->x),
                          48+2*(l->yOffset+a->y),2*a->scaleX,2*a->scaleY,
                          a->rotation,a->color,(a->color>>24)/255.f);
        }
        for (unsigned j=0;j<room->gameObjectCount;++j) {
            const Instance *a=placed+j;
            if (!a->visible || a->spriteIndex<0 || !layer_has_instance(l,a->instanceId) ||
                a->objectIndex==1278) continue;
            float px=a->x,py=a->y;
            submit_sprite(a->spriteIndex,(int)a->imageIndex,80+2*floorf(px),48+2*floorf(py),
                          2*a->imageXscale,2*a->imageYscale,a->imageAngle,a->imageBlend,a->imageAlpha);
        }
    }
}

static void finish_room(void) {
    vita2d_draw_rectangle(0,0,960,48,clear_color);
    vita2d_draw_rectangle(0,496,960,48,clear_color);
    vita2d_draw_rectangle(0,48,80,448,clear_color);
    vita2d_draw_rectangle(880,48,80,448,clear_color);
    end_frame();
}

static int title_frame(const Room *room,const Instance *actors,unsigned tick) {
    if (tick==145) room_report("Title: Press Start input window\n");
    if (sampling && tick!=145) return tick==150 ? 1 : 0;
    // Only the menu actor changes during this title slice. Continue ticking
    // input and alarms while reusing the displayed frame between changes.
    static int visible;
    int prompt=0;
    for (unsigned i=0;i<room->gameObjectCount;++i)
        if (actors[i].objectIndex==1269) prompt=actors[i].visible;
    static int refresh;
    if (!tick || visible!=prompt) refresh=3;
    if (sampling || refresh>0) {
        --refresh;
        begin_frame();
        room_sprites(room,actors,tick);
        finish_room();
        visible=prompt;
    }
    if (!sampling) sceDisplayWaitVblankStart();
    if (capture_menu && tick==145 && !check_display("ux0:data/stt-yyc-title-live.rgba") && sampling)
        failed=1;
    if (failed) return -1;
    if (sampling) return 0;
    int keys=poll_menu();
    return keys&16 ? -1 : keys;
}

static int options_frame(const Room *room,const Instance *actors,const MenuCommand *cmd,
                         unsigned count,unsigned tick) {
    // A slow frame must not stretch menu alarms. Advance missed ticks
    // without queuing stale frames, bounded to one second of simulation.
    static unsigned start;
    if (!tick) start=sceDisplayGetVcount();
    if (tick==110) room_report("Mode select: ready\n");
    if (!sampling) {
        unsigned now=sceDisplayGetVcount();
        if (now-start > tick+60) start=now-tick-60;
        if (now-start > tick+1 && tick!=110) return poll_menu();
        if (now-start <= tick) sceDisplayWaitVblankStart();
    }
    int competition=room->creationCodeId==2605;
    if (sampling && competition && tick!=110 && tick!=155)
        return tick==120 ? 8 : tick>160 ? -1 : 0;
    if (sampling && !competition && tick!=110 && tick!=135 && tick!=330) {
        if (tick==120) return 8;
        if (tick==140) return 4;
        if (tick==160) return 1;
        return tick>340 ? -1 : 0;
    }
    begin_frame();
    room_sprites(room,actors,tick);
    for (unsigned i=0;i<count;++i) {
        const MenuCommand *c=cmd+i;
        float x=80+2*c->x,y=48+2*c->y;
        if (c->sprite==2274) description_panel(c,x,y);
        else if (c->sprite>=0)
            menu_blit(c->sprite,c->image,x,y,2*c->sx,2*c->sy,c->palette);
        else menu_label(c,x,y);
    }
    finish_room();
    if (capture_menu && competition && (tick==110 || tick==155)) {
        if (!check_display(tick==110 ? "ux0:data/stt-yyc-competition.rgba" :
                "ux0:data/stt-yyc-balloon.rgba") && sampling) failed=1;
    } else if (capture_menu && (tick==110 || tick==135 || tick==330))
        if (!check_display(tick==110 ? "ux0:data/stt-yyc-mode.rgba" :
                      tick==135 ? "ux0:data/stt-yyc-selection.rgba" : "ux0:data/stt-yyc-game.rgba") && sampling) failed=1;
    return failed ? -1 : sampling ? 0 : poll_menu();
}

static int run_original_menu(int sample) {
    int id=find_room("rmTitleScreen");
    if (id<0) return -1;
    FILE *capture=fopen("ux0:data/stt-yyc-capture.flag","rb");
    capture_menu=capture!=NULL;
    if (capture) fclose(capture);
    sampling=sample;
    for (;;) {
        Room *room=game->room.rooms+id;
        DataWin_loadRoomPayload(game,id);
        int target=startup_title_play(game,room,0,title_frame);
        DataWin_freeRoomPayload(room);
        unload_scene();
        if (target<=0 || failed) return -1;
        if ((unsigned)target>=game->room.count) return -1;
        room_report("Title End Step requested rmMainMenu\n");
        int result;
        for (;;) {
            if ((unsigned)target>=game->room.count || !game->room.rooms[target].present) return -1;
            room=game->room.rooms+target;
            if (strcmp(room->name,"rmMainMenu") && strcmp(room->name,"rmMultiplayerSelectMode")) return -1;
            room_report(target==22 ? "Entering Competition\n" : "Entering Mode Select\n");
            DataWin_loadRoomPayload(game,target);
            result=startup_main_play(game,room,0,options_frame);
            DataWin_freeRoomPayload(room);
            unload_scene();
            if (failed || result<0) return -1;
            if (sample) {
                if (target==22) return 0;
                target=22;
                continue;
            }
            if (result==4) return 0;
            if (result!=18 && result!=22) break;
            target=result;
        }
        if (result==0) return -1;
        char line[128];
        snprintf(line,sizeof(line),"Unbound room destination %d. Returning to preview.\n",result);
        room_report(line);
        return -1;
    }
}

static int draw_title(const Font *font,int logo,MenuItem selected,int error) {
    const Sprite *art=game->sprt.sprites+logo;
    if (!art->width || !art->height) return 0;
    float scale=fminf(336.f/art->width,256.f/art->height);
    begin_frame();
    vita2d_draw_rectangle(48,64,400,416,0xff2b2118);
    vita2d_draw_rectangle(472,64,440,416,0xff241c16);
    submit_sprite(logo,0,248+(art->originX-art->width*0.5f)*scale,
                  272+(art->originY-art->height*0.5f)*scale,scale,scale,0,0xffffff,1);
    int ok=draw_menu_text(font,"Vita preview",504,88,2);
    for (unsigned i=0;i<MENU_COUNT;i++) {
        int y=146+i*58;
        vita2d_draw_rectangle(496,y,392,48,i==(unsigned)selected ? 0xffaa6741 : 0xff362a20);
        ok &= draw_menu_text(font,options[i],516,y+9,2);
    }
    ok &= draw_menu_text(font,"Up / Down     Cross select     Circle exit",504,403,1);
    if (error) ok &= draw_menu_text(font,"Scene unavailable. Check the game data.",504,438,1);
    end_frame();
    return ok && !failed;
}

static void wait_for_scene_back(void) {
    unsigned previous=SCE_CTRL_CROSS;
    for (;;) {
        SceCtrlData pad={0};
        sceCtrlPeekBufferPositive(0,&pad,1);
        unsigned pressed=pad.buttons & ~previous;
        if (pressed & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_START)) return;
        previous=pad.buttons;
        sceKernelDelayThread(16000);
    }
}

static int preview_scene(MenuItem selected) {
    int id=find_room(selected==BOOT_SCENE ? "rmBootUp" : "rmRWZ1");
    if (id<0) return 0;
    unload_scene();
    Room *room=game->room.rooms+id;
    DataWin_loadRoomPayload(game,id);
    int ok=room->payloadLoaded;
    if (ok && selected==BOOT_SCENE) {
        int first=find_room("rmStart");
        if (first<0) ok=0;
        else {
            DataWin_loadRoomPayload(game,first);
            Instance cartridge;
            ok=startup_boot_object(game,game->room.rooms+first,room,0,0,&cartridge) &&
               render_boot_layers(room,&cartridge,3,"ux0:data/stt-yyc-boot-alarm.rgba");
            DataWin_freeRoomPayload(game->room.rooms+first);
        }
    }
    if (ok && selected==WINTER_SCENE) {
        for (unsigned n=0;n<3 && ok;n++) ok=render_winter_frame(game,room,0);
        ok=ok && !failed && check_display("ux0:data/stt-yyc-zone.rgba");
    }
    DataWin_freeRoomPayload(room);
    if (ok) {
        room_report(selected==BOOT_SCENE ? "Menu: boot scene displayed\n" : "Menu: winter scene displayed\n");
        wait_for_scene_back();
    }
    unload_scene();
    failed=0;
    return ok;
}

// Returns 1 for the diagnostic suite, 0 for an ordinary Exit and -1 on load failure.
int run_title_menu(void) {
    DataWinParserOptions options={
        .parseGen8=true,.parseStrg=true,.parseObjt=true,.parseRoom=true,.parseSprt=true,
        .parseBgnd=true,.parseFont=true,.parseSond=true,.parseTpag=true,
        .lazyLoadRooms=true,.loadType=DATAWINLOADTYPE_LOAD_PER_CHUNK
    };
    const char *path="ux0:data/stt-yyc/assets/game.droid";
    FILE *installed=fopen(path,"rb");
    if (!installed) {
        room_report("Title menu: install game data in ux0:data/stt-yyc/assets/\n");
        return -1;
    }
    fclose(installed);
    DataWin *dw=DataWin_parse(path,options);
    if (!dw) return -1;
    if (!open_renderer(dw)) { DataWin_free(dw); return -1; }

    start_controller();
    menu_audio_start(dw);
    int menu_result=run_original_menu(0);
    menu_audio_stop();
    stop_controller();
    if (menu_result==0) {
        close_renderer();
        DataWin_free(dw);
        return 0;
    }
    failed=0;
    int result=-1, logo=find_sprite("sprMainTitle");
    const Font *font=menu_font();
    MenuItem selected=BOOT_SCENE;
    int error=0;
    if (logo>=0 && font && draw_title(font,logo,selected,error)) {
        FILE *capture=fopen("ux0:data/stt-yyc-capture.flag","rb");
        if (capture) {
            fclose(capture);
            check_display("ux0:data/stt-yyc-title.rgba");
        }
        room_report("Menu: title displayed\n");
        unsigned previous=0;
        int redraw=0;
        for (;;) {
            SceCtrlData pad={0};
            sceCtrlPeekBufferPositive(0,&pad,1);
            unsigned pressed=pad.buttons & ~previous;
            previous=pad.buttons;
            if (pressed & SCE_CTRL_CIRCLE) { result=0; break; }
            if (pressed & (SCE_CTRL_UP | SCE_CTRL_DOWN)) {
                selected=(selected+((pressed & SCE_CTRL_UP) ? MENU_COUNT-1 : 1))%MENU_COUNT;
                redraw=1;
            }
            if (pressed & SCE_CTRL_CROSS) {
                if (selected==QUIT || selected==DIAGNOSTICS) {
                    result=(selected==DIAGNOSTICS);
                    break;
                }
                error=!preview_scene(selected);
                sceCtrlPeekBufferPositive(0,&pad,1);
                previous=pad.buttons;
                redraw=1;
            }
            if (redraw && !draw_title(font,logo,selected,error)) break;
            redraw=0;
            sceKernelDelayThread(16000);
        }
    }
    close_renderer();
    DataWin_free(dw);
    return result;
}
