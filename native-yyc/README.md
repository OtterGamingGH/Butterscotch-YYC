# Sonic YYC object test

Install Butterscotch-YYC.vpk as its own application (STYP00002) and extract the standalone data ZIP into ux0:data/. The app starts in rmTitleScreen. Press Select to reach the Vita preview menu. Select **Run diagnostics** to exercise the ARMv7 event, room, graphics, save and audio checks. The suite writes results to ux0:data/stt-yyc-object.txt and exits. In Vita3K enable surface synchronization for framebuffer readback. See the project README for capture and unattended diagnostic flags.

The shared linker writes `build/link-report.csv` for all declared object events. See the [linker notes](../docs/DEVELOPMENT.md#shared-arm-event-linker) for runtime requirements and test limitations.

## What executes

The registry generator matches OBJT declarations in game.droid with exported ARM symbols in libyoyo.so. The Butterscotch event tables resolve handlers and parents. The tests check every resolved entry and miss against an independent parent walk. A compiled address identifies a handler. Execution requires an additional native binding for that handler and its dependencies.

The linker copies machine instructions, redirects audited external references and fails closed on unimplemented calls. It recognizes inherited-only wrappers by their instructions, branch destinations and global references. It checks the complete inherited chain before execution. The object tests also exercise parFloat (PreCreate, Create, Step, Draw, Alarm), objGameStartTails (Step), and the Step events of objLiftRWZ1 and objCircleLiftRWZ. The bridge preserves the runner's 16-byte scalar representation for events which write into returned slots, copying values to and from Butterscotch instance storage at event boundaries.

The resource test uses Butterscotch's parser directly on external game.droid. It checks object declarations and loads and releases the payload of each room. The output demo passes the game's title sprite to the compiled parFloat Draw event and sends its draw command to vita2d/GXM. This is a test scene. It implements the sprite transform used by this event. The current atlas reader accepts STT3 block-compressed pages and supports BC3, P8, and RGBA4444. The audio test streams 49,152 frames of a real stereo track at its original sample rate from an external audio group using a bounded file reader and Vita audio output.

## Build

Use the soft-float VitaSDK and libraries listed in the project README. Extract lib/armeabi-v7a/libyoyo.so from the original Android 1.2.8 APK and use assets/game.droid from that APK or from the matching game-data pack. In this directory:

    ./build.sh ./butterscotch /path/to/libyoyo.so /path/to/game.droid

The build produces build/Butterscotch-YYC.vpk and build/events.csv. The extractor accepts only the pinned original runner and its known startup-patched variant. It reads the game functions from your own copy.

## Scope

The independent app runs the original startup branch selection, the ring object events and the boot controller through its first two alarms. The early boot slice consumes neutral input, collects cue IDs at the audio boundary and uses the room's authored viewport. The remaining controllers, boot room creation, later alarms, the destination screens, gameplay and progress serialization still require native runtime bindings. The save regression exercises the original filename function and safe file replacement under `ux0:data/SonicSaves/`.

The original Action1 handlers are also bound for the boot skip and both introductions. The regression follows the original room requests into `rmTitleScreen` and exercises `objTSmenu` visibility and Draw using its placed instance. The flash actor is represented by a fixture. The title and mode selector also run on the normal entry path. The diagnostics exercise both confirm inputs, selection changes, entering and leaving the Main Game submenu and the four destination requests. The boot fade lifecycle and the title zigzag transition use distinct objects. Only the former runs through Destroy.

Game by Noah N. Copeland and contributors. Butterscotch source subset from ButterscotchRunner/Butterscotch at 6d72972be623e13c7871e233d508cdccec260eff (license in butterscotch/LICENSE). LZ4 source and license in lz4/. Game art comes from the installed game data. Built with VitaSDK and tested with Vita3K.
