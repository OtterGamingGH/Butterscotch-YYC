# Butterscotch YYC for PS Vita

> [!IMPORTANT]
> **STILL HASNT BEEN FINISHED**
>
> Experimental source preview. The original title sequence and menus, playable levels, and game progress are still pending. The current build opens a custom preview menu.

Butterscotch-YYC runs selected original compiled ARM32 events from Sonic Triple Trouble 16-Bit 1.2.8 using native Vita bindings. Butterscotch supplies asset parsing and instance storage, and vita2d submits graphics through sceGxm. The Vita executable runs the relinked events without loading the Android runner at runtime.

## Run

Build and install `Butterscotch-YYC.vpk`. It appears as Sonic Triple Trouble 16-bit (title ID STYP00002). Extract your separately prepared standalone data ZIP into `ux0:data/` so that `stt-yyc/assets/game.droid` is under that folder. The data pack contains the complete game asset tree, including all 39 audio groups, translations and original splash and manual images. It uses the Vita-prepared game.droid and STT3 atlases.

Use the directional pad to move through the menu and Cross to select. **Boot scene** shows the cartridge and boot backgrounds after the native boot alarms. **Robotnik Winter preview** shows the opening section of the first act. Press Circle, Cross or Start inside a preview to return to the title. Press Circle at the title to exit.

**Run diagnostics** runs the full regression checks and exits. Read the results in `ux0:data/stt-yyc-object.txt`. For unattended testing, create an empty `ux0:data/stt-yyc-diagnostics.flag` to run the suite at launch. Remove it to restore the normal title menu.

To capture frames, create an empty `ux0:data/stt-yyc-capture.flag`. The app writes `stt-yyc-title.rgba`, `stt-yyc-boot-alarm.rgba` and `stt-yyc-zone.rgba` under `ux0:data/` when it displays each scene. The full diagnostics also capture the boot backgrounds in `stt-yyc-frame.rgba`. Captures are 960 × 544 in RGBA order.

## Build from source

Install the soft-float VitaSDK with vita2d, libsndfile, libogg, libvorbis and FLAC. Set VITASDK to that SDK. Use Python 3 and GNU binutils for arm-vita-eabi. Extract lib/armeabi-v7a/libyoyo.so from the supported Android APK. From the project root run

    sh native-yyc/build.sh native-yyc/butterscotch /path/to/original/libyoyo.so /path/to/game.droid

Find the VPK in native-yyc/build. The generator verifies the runner hash, maps game object events and relinks selected machine instructions with explicit native bindings. It runs only at build time. This repository includes the LiveArea and manual. The APK, Android libraries, external game data, and prebuilt VPK are separate from the source.

## Coverage

The standalone VPK runs the original compiled `rmStart` room Create function and verifies its four room destinations with all eight combinations of the unlock flags. The default destination selects the real `rmBootUp` room payload. Its original boot controller Create, Step and alarm handlers run through 277 neutral-input ticks. Both alarm handlers fire in their original slot order and issue their sound cues to the audio boundary. The compositor uses the resulting layer state and cartridge instance from the game data.

The startup tests also run 240 original Begin Step events on the ring instance from `rmStart`. The Robotnik Winter rendering probe draws the tile and sprite asset layers around the first terrain chunk below `objStartPlace`. The independent lift movement checks do not drive that scenery probe.

The native save services resolve the filenames produced by the original `save_file_name` script under `ux0:data/SonicSaves/`. Tests use a temporary file in that folder to check reads, replacement and recovery when the primary file is absent. The diagnostic never writes a game progress file.

Remaining startup work includes the other `rmStart` controllers, the `rmBootUp` room and instance creation scripts, the rest of the boot sequence, input action initialization and sound cue playback. The Vita preview menu is implemented locally. The original YYC title sequence, player movement and collision, and game progress serialization are pending.

## Contributing

Start with the [development handoff](docs/DEVELOPMENT.md) for the source map, test procedure, and original title-flow milestones. [AGENTS.md](AGENTS.md) holds shared repository instructions, and [CLAUDE.md](CLAUDE.md) adds a Claude Code workflow.

## Credits

Sonic Triple Trouble 16-Bit and its art by Noah N. Copeland and the Sonic Triple Trouble 16-Bit team. Sonic the Hedgehog belongs to SEGA. ButterscotchRunner/Butterscotch supplies the parser, event tables and instance storage. The renderer uses the VitaSDK community's vita2d and the GXM interface. Wolff's DeltaruneVita supplied the reference for tile culling and tileset addressing. LZ4 by Yann Collet is included with its license. Third-party source licenses accompany the code.

For a pixel check of the boot backgrounds, run the following command on a host with Python, Pillow, NumPy and liblz4. The reference reads the two 1.2.8 atlas regions independently and compares RGB values at each of the 89,600 logical pixel centers.

    python3 tests/compare_boot.py /path/to/atlases.bin /path/to/stt-yyc-frame.rgba
