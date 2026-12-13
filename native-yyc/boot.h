#ifndef STT_YYC_BOOT_H
#define STT_YYC_BOOT_H

#include "instance.h"

int startup_route(DataWin *, const Room *, int *);
int startup_boot_object(DataWin *, const Room *, Room *, unsigned seed, int language,
                        Instance *output);
int startup_boot_skip(DataWin *, const Room *, Room *, int *);
int startup_title_prompt(DataWin *, const Room *, Instance *);
int startup_prologue_skip(DataWin *, Room *, int *);
typedef int (*TitleFrame)(const Room *, const Instance *, unsigned);
int startup_title_play(DataWin *, Room *, int, TitleFrame);
typedef struct { int sprite, image, align, colour, font, palette; float x,y,sx,sy; int wrap, line_height; char text[64]; } MenuCommand;
typedef int (*MenuFrame)(const Room *,const Instance *,const MenuCommand *,unsigned,unsigned);
int startup_main_play(DataWin *, Room *, int, MenuFrame);
void menu_audio_start(DataWin *);
void menu_audio_play(int);
void menu_audio_fade(void);
void menu_audio_stop(void);
#endif
