#include "linked.h"
#include "boot.h"
#include <stdio.h>
extern int test_graphics(DataWin *, int, int, const Instance *), test_audio(DataWin *);
extern void room_report(const char *);
extern int check_game_objects(DataWin *dw);
extern int test_startup_ring(DataWin *, const Room *);
static int test_startup(DataWin *game, int *boot_room, int *presents_room) {
    if (!game->gen8.roomOrderCount) return 0;
    int first=game->gen8.roomOrder[0], destination=-1;
    if ((unsigned)first>=game->room.count) return 0;
    Room *start=game->room.rooms+first;
    DataWin_loadRoomPayload(game,first);
    int passed=start->payloadLoaded && startup_route(game,start,&destination);
    if (passed)
        room_report("PASS: original rmStart room Create, all eight unlock-flag combinations\n");
    if (passed && strcmp(game->room.rooms[destination].name,"rmBootUp")==0) {
        Room *boot=game->room.rooms+destination;
        for (unsigned seed=0;passed && seed<8;seed++) {
            DataWin_loadRoomPayload(game,destination);
            passed=boot->payloadLoaded && startup_boot_object(game,start,boot,seed,seed&1 ? 11 : 0,NULL);
            DataWin_freeRoomPayload(boot);
        }
        if (passed) {
            int target=-1;
            DataWin_loadRoomPayload(game,destination);
            passed=boot->payloadLoaded && startup_boot_skip(game,start,boot,&target) &&
                   (unsigned)target<game->room.count && !strcmp(game->room.rooms[target].name,"rmPresents");
            DataWin_freeRoomPayload(boot);
            if (passed) *presents_room=target;
            room_report(passed ? "PASS: original Boot Alarm 8 spawns objFadeRoom, whose Destroy requests rmPresents\n" :
                                 "FAIL: original boot Action1 transition request\n");
        }
    } else passed=0;
    DataWin_freeRoomPayload(start);
    if (passed) *boot_room=destination;
    room_report(passed ? "PASS: original objBootUp Create, 277 Steps and Alarms 0 and 1 advanced the boot scene\n" :
                         "FAIL: original startup transition or object state mismatch\n");
    return passed;
}
static int test_title_route(DataWin *game, int room_index, int *title_room, Instance *prompt) {
    const char *names[] = {"rmPresents", "rmPresents2", "rmTitleScreen"};
    for (unsigned i=0; i<2; ++i) {
        if ((unsigned)room_index>=game->room.count ||
            strcmp(game->room.rooms[room_index].name,names[i])) return 0;
        Room *room=game->room.rooms+room_index;
        DataWin_loadRoomPayload(game,room_index);
        int next=-1;
        int passed=startup_prologue_skip(game,room,&next);
        DataWin_freeRoomPayload(room);
        if (!passed) return 0;
        room_index=next;
    }
    if ((unsigned)room_index>=game->room.count ||
        strcmp(game->room.rooms[room_index].name,names[2])) return 0;
    room_report("PASS: original prologue room Create and Action1 Step handlers reach rmTitleScreen\n");
    Room *title=game->room.rooms+room_index;
    DataWin_loadRoomPayload(game,room_index);
    int passed=startup_title_prompt(game,title,prompt);
    if (passed) {
        passed=startup_title_play(game,title,1,NULL)==18 && startup_title_play(game,title,2,NULL)==18;
        room_report(passed ? "PASS: title Create and End Step requested rmMainMenu for Cross and Start\n" : "FAIL: title input\n");
    }
    DataWin_freeRoomPayload(title);
    if (passed && (game->room.count<=18 || !game->room.rooms[18].present ||
        strcmp(game->room.rooms[18].name,"rmMainMenu"))) passed=0;
    if (passed) {
        DataWin_loadRoomPayload(game,18);
        passed=startup_main_play(game,game->room.rooms+18,1,NULL)==1;
        const int destinations[]={22,19,4,15,21};
        const char *names[]={"Competition","Options","Exit Game","Story Mode","Free Play"};
        for (int i=0;passed && i<5;++i) {
            int target=startup_main_play(game,game->room.rooms+18,i+2,NULL);
            char line[128];
            snprintf(line,sizeof(line),"Mode select %s returned %d, expected %d\n",names[i],target,destinations[i]);
            room_report(line);
            passed=target==destinations[i];
        }
        DataWin_freeRoomPayload(game->room.rooms+18);
        room_report(passed ? "PASS: native main menu confirm\n" : "FAIL: native main menu\n");
    }
    if (passed && game->room.count>22 && game->room.rooms[22].present) {
        DataWin_loadRoomPayload(game,22);
        const int expected[]={37,23,23,23,18,18};
        for (int i=0;i<6;++i) {
            int target=startup_main_play(game,game->room.rooms+22,i,NULL);
            char line[100];
            snprintf(line,sizeof(line),"Competition input %d requested room %d, expected %d\n",i,target,expected[i]);
            room_report(line);
            if (target!=expected[i]) passed=0;
        }
        DataWin_freeRoomPayload(game->room.rooms+22);
        room_report(passed ? "PASS: Competition returned to mode selection\n" : "FAIL: Competition return\n");
    }
    if (passed) *title_room=room_index;
    room_report(passed ? "PASS: original title menu Alarm 0 reveals the prompt and Draw submits it\n" :
                         "FAIL: original title menu visibility alarm or draw command\n");
    return passed;
}
int test_rooms(void) {
    const char *path="ux0:data/stt-yyc/assets/game.droid";
    FILE *file=fopen(path,"rb");
    if (!file) {
        room_report("Missing external room data: install Sonic's loose data to enable this test.\n");
        return 0;
    }
    fclose(file);
    DataWinParserOptions options={
        .parseGen8=true,.parseStrg=true,.parseObjt=true,.parseRoom=true,
        .parseExtn=true,.parseOptn=true,.parseLang=true,.parseSond=true,.parseAgrp=true,
        .parseSprt=true,.parseBgnd=true,.parsePath=true,.parseScpt=true,.parseGlob=true,
        .parseShdr=true,.parseFont=true,.parseTmln=true,.parseTgin=true,.parseTpag=true,
        .parseTxtr=true,.parseAudo=true,.lazyLoadTextures=true,.lazyLoadAudio=true,
        .lazyLoadRooms=true,.loadType=DATAWINLOADTYPE_LOAD_PER_CHUNK
    };
    DataWin *dw=DataWin_parse(path,options);
    if (!dw) return 0;
    int passed=check_game_objects(dw) && test_scene_access(dw) && test_collision(dw) && test_chains(dw);
    unsigned loaded=0,placements=0;
    for (unsigned i=0;i<dw->room.count && passed;i++) {
        Room *room=&dw->room.rooms[i];
        if (!room->present) continue;
        DataWin_loadRoomPayload(dw,i);
        passed=room->payloadLoaded;
        if (passed && dw->gen8.roomOrderCount && i==(unsigned)dw->gen8.roomOrder[0]) {
            passed=test_startup_ring(dw,room);
            room_report(passed ? "PASS: rmStart ring Create and 240 compiled Begin Step events\n" :
                                 "FAIL: rmStart ring initialization or animation mismatch\n");
        }
        if (!strcmp(room->name,"rmBootUp")) passed=passed && room->gameObjectCount==2;
        if (!strcmp(room->name,"rmGTZ1")) passed=passed && room->gameObjectCount==1093;
        loaded++;
        placements+=room->gameObjectCount;
        DataWin_freeRoomPayload(room);
    }
    char info[160];
    snprintf(info,sizeof(info),"Imported %u rooms, %u placed instances from external game.droid; object/event match=%d\n",loaded,placements,passed);
    room_report(info);
    snprintf(info,sizeof(info),"Assets: %u sprites, %u fonts, %u paths, %u sounds, %u texture pages\n",dw->sprt.count,dw->font.count,dw->path.count,dw->sond.count,dw->txtr.count);
    room_report(info);
    int boot_room=-1, presents_room=-1, title_room=-1;
    Instance prompt;
    if (passed) passed=test_startup(dw,&boot_room,&presents_room);
    if (passed) passed=test_title_route(dw,presents_room,&title_room,&prompt);
    if (passed) passed=test_audio(dw);
    if (passed) passed=test_graphics(dw,boot_room,title_room,&prompt);
    DataWin_free(dw);
    return passed && loaded==95;
}
