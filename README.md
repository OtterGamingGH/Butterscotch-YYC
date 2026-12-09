# Butterscotch YYC for PS Vita

> [!IMPORTANT]
> **STILL HASNT BEEN FINISHED**
>
> Experimental source preview. The original title sequence and menus, playable levels, and game progress are still pending. The current build opens a custom preview menu.

Butterscotch-YYC runs selected original compiled ARM32 events from Sonic Triple Trouble 16-Bit 1.2.8 using native Vita bindings. Butterscotch supplies asset parsing and instance storage, and vita2d submits graphics through sceGxm. The Vita executable runs the relinked events without loading the Android runner at runtime.

## Run

Build and install `Butterscotch-YYC.vpk`. It appears as Sonic Triple Trouble 16-bit (title ID STYP00002). Generate the data ZIP from your local Android 1.2.8 ARMv7 APK using the [data patcher](#prepare-game-data). Extract it into `ux0:data/` so that `stt-yyc/assets/game.droid` is under that folder.

Use the directional pad to move through the menu and Cross to select. **Boot scene** shows the cartridge and boot backgrounds after the native boot alarms. **Robotnik Winter preview** shows the opening section of the first act. Press Circle, Cross or Start inside a preview to return to the title. Press Circle at the title to exit.

**Run diagnostics** runs the full regression checks and exits. Read the results in `ux0:data/stt-yyc-object.txt`. For unattended testing, create an empty `ux0:data/stt-yyc-diagnostics.flag` to run the suite at launch. Remove it to restore the normal title menu.

To capture frames, create an empty `ux0:data/stt-yyc-capture.flag`. The app writes `stt-yyc-title.rgba`, `stt-yyc-boot-alarm.rgba` and `stt-yyc-zone.rgba` under `ux0:data/` when it displays each scene. The full diagnostics also capture the boot backgrounds in `stt-yyc-frame.rgba` and the title object in `stt-yyc-title-prompt.rgba`. Captures are 960 × 544 in RGBA order.

## Prepare game data

Use Python 3.11 or newer, a host C compiler, and FFmpeg with the `libvorbis` encoder. Install the patcher dependencies and run it from the repository root.

```sh
python3 -m pip install -r tools/data_patcher/requirements.txt
python3 tools/data_patcher/patcher.py /path/to/sonic-armv7.apk Butterscotch-YYC-data.zip
```

The patcher follows the DeltaruneVita workflow of converting a user's original files on their computer. It checks the input release, retains the complete asset tree and 39 audio groups, and produces the Vita-prepared `game.droid` and STT3 texture pages. It reports its per-page texture choices and writes a ZIP ready to extract into `ux0:data/`. Use `--cc gcc` if your host compiler is named `gcc`. Use `--force` when you intend to replace an existing output ZIP.

The patcher and the VPK build are separate commands. The Android libraries are build inputs, and the data ZIP contains the asset tree only. See the [data contract and checks](docs/DEVELOPMENT.md#patcher-and-runtime-data) for maintenance details.

## Build from source

Install the soft-float VitaSDK with vita2d, libsndfile, libogg, libvorbis and FLAC. Set VITASDK to that SDK. Use Python 3 and GNU binutils for arm-vita-eabi. Extract lib/armeabi-v7a/libyoyo.so from the supported Android APK. From the project root run

    sh native-yyc/build.sh native-yyc/butterscotch /path/to/original/libyoyo.so /path/to/game.droid

Find the VPK in native-yyc/build. The generator verifies the runner hash, maps game object events and relinks selected machine instructions with explicit native bindings. It runs only at build time. This repository includes the LiveArea and manual. The APK, Android libraries, external game data, and prebuilt VPK are separate from the source.

## Coverage

The standalone VPK runs the original compiled `rmStart` room Create function and verifies its four room destinations with all eight combinations of the unlock flags. The default destination selects the real `rmBootUp` room payload. Its original boot controller Create, Step and alarm handlers run through 277 neutral-input ticks. Both alarm handlers fire in their original slot order and issue their sound cues to the audio boundary. The compositor uses the resulting layer state and cartridge instance from the game data.

The startup diagnostics also run the original boot and introduction Action1 handlers. The game code requests transitions through `rmPresents` and `rmPresents2` to `rmTitleScreen`. The diagnostic follows those requests, executes the placed title menu object's visibility alarm and Draw handler, and renders its original Press Start sprite. The test supplies scripted input and a flash-instance fixture. The boot skip test runs the original room fade actor from Create through Destroy, which requests the transition to the first introduction room. Both original introduction room Create handlers run before their Action1 steps. The full title scene, its initialization scripts and input-driven exit remain pending.

The startup tests also run 240 original Begin Step events on the ring instance from `rmStart`. The Robotnik Winter rendering probe draws the tile and sprite asset layers around the first terrain chunk below `objStartPlace`. The independent lift movement checks do not drive that scenery probe.

The native save services resolve the filenames produced by the original `save_file_name` script under `ux0:data/SonicSaves/`. Tests use a temporary file in that folder to check reads, replacement and recovery when the primary file is absent. The diagnostic never writes a game progress file.

Remaining startup work includes the other `rmStart` controllers, the `rmBootUp` room and instance creation scripts, the rest of the boot sequence, input action initialization and sound cue playback. The Vita preview menu is implemented locally. The original YYC title sequence, player movement and collision, and game progress serialization are pending.

## Contributing

Start with the [development handoff](docs/DEVELOPMENT.md) for the source map, test procedure, and original title-flow milestones. [AGENTS.md](AGENTS.md) holds shared repository instructions, and [CLAUDE.md](CLAUDE.md) adds a Claude Code workflow.

## Credits

Sonic Triple Trouble 16-Bit and its art are by Noah N. Copeland and the Sonic Triple Trouble 16-Bit team. Sonic the Hedgehog belongs to SEGA. See [CREDITS.md](CREDITS.md) for the GitHub authors, contributors, upstream projects, and license locations.

For a pixel check of the boot backgrounds, run the following command on a host with Python, Pillow, NumPy and liblz4. The reference reads the two 1.2.8 atlas regions independently and compares RGB values at each of the 89,600 logical pixel centers.

    python3 tests/compare_boot.py /path/to/atlases.bin /path/to/stt-yyc-frame.rgba
