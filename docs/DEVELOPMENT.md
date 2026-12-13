# Development handoff

The current source is an experimental Vita preview of Sonic Triple Trouble 16-Bit 1.2.8. The runtime can execute selected original ARM32 game handlers and render scene previews. Normal launch starts at the title. The complete boot sequence, destination screens, playable levels and progress remain open.

Read the [shared agent instructions](../AGENTS.md) before making changes and the [native runtime notes](../native-yyc/README.md) for a summary of the relinking approach.

## Source map

| Area | Start here | What to inspect |
| --- | --- | --- |
| Supported build and packaging | [build.sh](../native-yyc/build.sh) | Compiler options, linker-script adjustment, Vita module conversion, SFO, LiveArea and manual files |
| Event discovery | [registry.py](../native-yyc/registry.py), [registry.c](../native-yyc/registry.c), [wrappers.py](../native-yyc/wrappers.py), [scalar_link.py](../native-yyc/scalar_link.py), [linked.h](../native-yyc/linked.h) | OBJT-to-symbol mapping, event slots, inherited owner, verified forwarding wrappers |
| Relinking original ARM code | [extract.py](../native-yyc/extract.py), [boot_extract.py](../native-yyc/boot_extract.py), [boot_ids.h](../native-yyc/boot_ids.h) | Input hashes, audited addresses, PC-relative references, linked branches, engine-call identifiers |
| Value ABI and storage | [scalar.h](../native-yyc/scalar.h), [yyc_values.c](../native-yyc/yyc_values.c), [instance.h](../native-yyc/butterscotch/src/instance.h) | Soft-float ABI, 16-byte slots, value ownership, native instance fields |
| Native instance lifecycle | [lifecycle.c](../native-yyc/lifecycle.c), [lifecycle.h](../native-yyc/lifecycle.h) | Shared scheduling and dispatch for audited YYC bindings, with alarm ordering adapted from Butterscotch |
| Entry point and startup | [probe.c](../native-yyc/probe.c), [rooms.c](../native-yyc/rooms.c), [startup.c](../native-yyc/startup.c), [boot.c](../native-yyc/boot.c) | Preview versus diagnostics entry, room payload lookup, original room selection, boot alarms and steps |
| Rendering and previews | [graphics.c](../native-yyc/graphics.c), [zone.c](../native-yyc/zone.c), [compare_boot.py](../tests/compare_boot.py) | GXM submission, STT3 texture pages, viewport and culling, framebuffer readback, pixel check |
| Audio and saves | [audio.c](../native-yyc/audio.c), [save.c](../native-yyc/save.c) | Bounded audio-group streaming, save file naming, isolated path and replacement checks |
| Host data patcher | [patcher.py](../tools/data_patcher/patcher.py), [media.py](../tools/data_patcher/media.py) | Original APK validation, data transformation, per-page texture policy, audio banks, data ZIP |
| App assets | [sce_sys](../sce_sys/) | LiveArea template, launch artwork, and manual pages |

## Reproducible build

Use a soft-float VitaSDK with the `arm-vita-eabi` toolchain, including GNU binutils, plus vita2d, libsndfile, libogg, libvorbis, FLAC, Opus, mpg123 and LAME. The build also needs Python 3 and a POSIX shell. Start from the root of this repository and use the matching 1.2.8 build inputs from your local game copy. The Android build input is `lib/armeabi-v7a/libyoyo.so`. Use the corresponding `assets/game.droid` for registry generation. The extractor lists the accepted SHA-256 values.

```sh
export VITASDK=/absolute/path/to/vitasdk
sh native-yyc/build.sh native-yyc/butterscotch \
  /absolute/path/to/libyoyo.so /absolute/path/to/game.droid
unzip -t native-yyc/build/Butterscotch-YYC.vpk
```

The VPK and extracted build products are written to `native-yyc/build/`. Use `events.csv` there to look up original handlers by object, event type and subtype. Use the generated `events.S` to inspect the relinked function and the local ELF to verify ARM symbols and relocations. The Android library is a host build input. The VPK contains the linked Vita executable and app packaging assets. Runtime assets come from a separately prepared Vita data pack.

The build script preserves relocations and leaves room for metadata that `vita-elf-create` adds to the executable segment. When an ELF or VPK fails during startup, check those build assumptions before attributing the problem to a game event.

## Local data and diagnostics

| Path | Purpose |
| --- | --- |
| `ux0:data/stt-yyc/assets/game.droid` | Matching runtime room, object, and asset metadata |
| `ux0:data/stt-yyc/assets/atlases.bin` | Vita-prepared STT3 atlas file. The renderer accepts BC3, P8, and RGBA4444 pages |
| `ux0:data/stt-yyc/assets/audiogroup*.dat` | Audio-group data used by the bounded streamer |
| `ux0:data/SonicSaves/` | Standalone save directory. The diagnostic uses a temporary file |
| `ux0:data/stt-yyc-diagnostics.flag` | Empty marker to start the full suite at launch. Remove it before checking ordinary startup |
| `ux0:data/stt-yyc-capture.flag` | Empty marker to write framebuffer captures while exercising the relevant scene |
| `ux0:data/stt-yyc-object.txt` | Runtime and diagnostic log. Preserve each run's log before the next launch |

A raw `.rgba` capture is 960 × 544 with four bytes per pixel in RGBA order. Enable surface synchronization in Vita3K for framebuffer-readback tests. Use the emulator's configured Vita filesystem to find the `ux0` paths.

## Patcher and runtime data

The host [patcher](../tools/data_patcher/patcher.py) is the source of the installable ZIP. It accepts the pinned original Android 1.2.8 ARMv7 APK, identified by SHA-256. Use the command in the [README](../README.md#prepare-game-data) to generate fresh runtime data. The ZIP starts at `stt-yyc/assets/` and keeps the original asset filenames, localization data, all 39 audio groups, the updated `game.droid`, and `atlases.bin`. It contains no Android libraries. Runtime dependencies remain separate from host patcher dependencies.

- **Textures.** The patcher decodes the original TXTR pages and preserves the 28 texture page IDs, replacing embedded image payloads with page markers. The STT3 file holds a header, page directory and LZ4 blocks. The encoder protects selected UI and font pages and evaluates BC3 against the decoded original on black and white backgrounds. It uses swizzled BC3 where error stays within policy, RGBA4444 where it does not, and P8 for eligible small palettes. Use `graphics.c` as the reader reference.
- **Audio.** The patcher rebuilds AUDO offsets and sizes while retaining SOND resource ordering and sample IDs. It retains existing Vorbis data and converts selected PCM tracks for bounded streaming. The existing resampling policy checks its error threshold before reducing other PCM samples. Check `audio.c` and the SOND/AUDO offsets together if you change the bank layout.
- **Build/runtime boundary.** The patcher carries forward the existing shader-metadata transformation in `game.droid` for compatibility with the current data pack. The native GXM preview does not load the Android shader programs.

Update the patcher in the same change whenever the VPK expects different external data. Check `unzip -t`, verify the member layout, boot Vita3K with the new pack, and exercise the resource paths affected by the change. Use the pixel check below when changing texture policy. For audio changes, check stream format, duration, and real playback as well as file size.

## Verification checklist

1. **Ordinary boot.** Install the freshly built VPK and use an isolated test data setup with the matching assets. Launch with the diagnostics marker absent. Confirm Press Start appears. Use Cross, Down and Up, then open Main Game. Test Circle and Back separately. Use Select for the preview and verify exit. Record any scripted inputs used to exercise this.
2. **Runtime regression.** Select **Run diagnostics** or use the diagnostics marker. Check the log through to its final result and capture the process exit status when available. The previously verified baseline ends with `PASS: 4800 frame comparisons, 0 mismatches` and separately reports room, native boot alarms, the scripted prologue route, title prompt, audio streaming, rendering/readback, and save coverage.
3. **Pixel comparison.** Enable captures and run diagnostics. Compare the `stt-yyc-frame.rgba` diagnostic boot-background frame with the same atlas input. The script requires Python, Pillow, NumPy, and `liblz4.so.1` on the host. A match establishes agreement for the sampled 400 × 224 background pixels in this scene.

   ```sh
   python3 tests/compare_boot.py /path/to/atlases.bin /path/to/stt-yyc-frame.rgba
   ```

4. **Changed behavior.** Exercise the exact event, transition, or save operation that changed. Record the game build, VitaSDK or Vita3K version, renderer settings when relevant, and the first failure if a check fails. For hardware questions, repeat the relevant scenario on Vita with the same data and label the result separately.

## Native lifecycle proof of concept

The lifecycle driver uses Butterscotch's `Instance` and inherited event resolution. It receives a fixed set of actor adapters and uses the resolved event addresses to select native handlers. The handlers retain their existing typed YYC ABI views. A missing event is skipped. A resolved event without a binding produces a diagnostic with the object, event, subtype, and original address.

The shared tick runs Begin Step, ascending alarm slots across instances, Step, linear movement, then End Step. Draw dispatch respects instance visibility. The startup ring, boot controller, and prologue tests use this tick. The title tests exercise Create, Alarm, End Step and Draw. The main menu uses the same scene scheduler. The tests use initial state from the authored room placements and retain their existing independent checks for timing and transitions.

Room staging now initializes every placed instance from the game data and applies authored transforms, layer IDs, and depths. The title test uses that staged data to find the original menu object. The title and main menu room and placement scripts are linked by the pinned addresses in boot_extract.py.

During the boot skip test, original Alarm 8 requests the fade. Its bridge appends an `objFadeRoom` instance during the alarm pass and synchronously dispatches its original Create event, including inherited `parFade` Create. The game then runs the fade actor's Step and Alarm events and queues its destination from the original Destroy handler. The fade's Draw GUI and the exact behavior of the original resize-view script remain outside this check.

The follow-on test executes the original `rmPresents` and `rmPresents2` room Create handlers. It checks room type, score, the persistent audio manager state, and the viewport requested through the Vita bridge, then runs the Action1 steps. The diagnostic uses a scripted press edge and a seeded audio manager instance. The prologue placement scripts and visual presentation loop remain pending.

## Continue the original title flow

| Verified slice | Work needed to advance |
| --- | --- |
| `rmStart` Create selects a room using the original code and unlock flags | Finish the required startup controllers and room or instance creation hooks |
| `objBootUp` Create, Step, and the first two alarms run through 277 neutral-input ticks | Trace the rest of the idle startup and bind the remaining object creation, fade lifecycle, and audio services |
| The boot compositor draws authored backgrounds and the cartridge from that boot slice | The scripted Action1 branch requests the authored prologue and title rooms. Run those transitions from the normal entry point with the real input path and room creation order |
| The title placement scripts, room Create and objTSmenu End Step request rmMainMenu | Run objTS_Setup and the animated title actors. Implement the objZigZagClose lifecycle and drawing |
| parMenuObject Create, alarms 0–3, Step, User 0, Draw and the original scr_draw_menu_item drive the English menus | Replace the deferred NextMenu handoff with the original Destroy iterator. Verify palette timing, add other languages and remaining sound effects |

The normal path starts at room 13. Cross and Start reach the original End Step at `0x01fc4608`. Its call to `scr_zig_to_room` creates a native transition instance and assigns the target. The room handoff currently occurs after the event. The transition animation is still pending. External data format and the save directory are unchanged.

The suite checks `rmDataSelect` (15), `rmFreePlaySelectCharacter` (21), `rmMenuOptions` (19) and `rmMultiplayerSelectMode` (22). Room 22 runs its placement, room Create and 2P mode Init, Confirm and Return handlers. Campaign requests room 37. Balloon, Battle and Race request room 23 with different game types. Both Back and Circle request room 18. Rooms 15, 19, 21, 23 and 37 are still pending. Destination code must run and render before claiming support. Start with the data selector and its room Create and placement scripts. Keep the existing fallback until the new room can return safely.

The menu bridge supports flat arrays for specific variable slots and scoped English translation keys. It does not implement a general array or JSON runtime. The generated relinker resolves PC-relative table loads in each pinned ARM body and rejects unknown references. Check new script call signatures, especially soft-float arguments, before adding entries to its address map.

When a call stops at an unsupported boundary, find the actual ARM caller and inspect its arguments and subsequent use of the return value. Verify whether the service needs object state, a defined return value, side effects, or several of these. Add the binding and rerun the same event path before expanding coverage. A mapped symbol or an image resembling a scene is insufficient evidence that the original menu ran.

## Shared ARM event linker

The build reads the ARM symbol sizes and relocation names using VitaSDK readelf. The pinned input hashes and PLT order matter. The wrapper matcher runs first. The scalar pass reads direct calls, branch targets and PC-relative references in the remaining object bodies. It emits supported bodies into the Vita executable, remaps variable cells and writes an independent parent walk into the build report. Unrecognized dependencies block that body. The generic pass is specific to the pinned compiler patterns and is not a general ARM disassembler.

Read `build/link-report.csv` by object, event and subtype. A `scalar_link` value of `wrapper` or `scalar` identifies an emitted body. The `chain` column identifies a complete inherited route, a missing parent address, or a blocked body. The dependencies column names the unresolved references detected by this pass. A dedicated adapter can cover an event that the shared dispatcher cannot. These figures exclude standalone scripts and room creation code.

An actor must opt into shared dispatch with a LinkedActor. Set its instance and game with linked_init, supply the global scope and draw sink where required, and call linked_clear when releasing it. The native lifecycle checks explicit bindings first. The generic path checks the entire inherited route before invocation. The moving menu shapes exercise this path with persistent actor state. Their parent chooses a sprite frame, sets image speed and uses move_wrap in the 400 by 224 menu viewport. The seed is fixed for reproducible menu runs.

The diagnostics run each complete chain separately with synthetic scalar inputs. Unset fixture slots start at one, the view width is 400 and the abstract 90s parent gets a concrete child sprite. The test checks dispatch, inherited call counts, owner and context restoration, finite draw arguments and agreement with the build-time chain count. It supplies the same actor for self and other. Real collisions, room-specific globals, resource ownership and complete gameplay need separate tests. Avoid enabling a whole room on the strength of the fixture result.

For the 1.2.8 ARMv7 input, the expected generic report contains 1,550 wrappers and 1,773 additional bodies. Of these, 60 need a missing parent. The runtime should exercise 3,263 complete chains and 5,865 calls. To expand coverage, group the blocked rows by dependency and inspect actual calling sites before adding a service. The report still has 2,846 blocked bodies. Major dependencies include instance creation, camera queries and sound scripts.

## Instance iteration and cross-instance access

The bridge in [scene_access.c](../native-yyc/scene_access.c) implements scalar room selectors for linked actors. Supply a stable NativeScene and assign its address to each participating LinkedActor before dispatch. The caller owns the instance, its adapter and the scene array. Keep their addresses valid through event completion. Native spawns attach the new adapter before Create. A missing scene blocks any chain that requires the scene service. Only actors with a linked adapter can participate. The title menu's separate controller uses its own ABI.

- The original ARMv7 iterator uses four 32-bit fields for the saved self, saved other, allocation and cursor. The bridge snapshots live matches at entry and walks the snapshot backwards. Added actors become visible to the next loop. Destroyed or inactive actors are skipped. Nested loops restore both scopes. Inline cleanup accepts only owned iterator allocations.
- Object IDs include descendants. Instance IDs begin at 100000. A scalar read uses the first match in scene order. Object writes reach all live matches. The bridge supports self, other, all, noone and an attached global actor. Indexed access is limited to alarms. Custom scalar slots use YYC assignment and retain string ownership. General arrays, structs, object changes and unlinked actors remain outside this path.
- Pass distinct self and other actors through linked_dispatch_other when an event supplies a counterpart. The collision pass does this automatically for linked actors.
- The general test gives scene-dependent chains synthetic peers for present object types. The rmSPZ1 coaster trigger uses its authored ID 104364. This coverage checks ABI and dispatch only. The dedicated tests separately run the compiled launcher alarm on two matching characters, the two Robotnik Winter parallax alarms, and the final background alarm. They assert actual field values, filtering and cleanup. Further tests cover nested loops, a changing scene count, inheritance, exact IDs, alarm masks and string retention.

## Legacy calls and sprite collisions

[scalar_link.py](../native-yyc/scalar_link.py) assigns local IDs to 23 supported legacy functions. Each ID occupies the second word of a function record. The original handler passes self, other, the output slot, the argument count, the ID and an array of slot pointers. Keep the arity table in [collision.c](../native-yyc/collision.c) synchronized with the generator. Unsupported function records block linkage. The direct instance_exists and soft-float absolute value calls use separate entry points.

- Numeric calls cover rounding, trigonometry, interpolation, clamping, point distance and direction, and sprite dimensions, origins and frame counts.
- Scene calls cover place_meeting, place_empty, instance_place, instance_nearest, distance_to_object, collision_point and collision_rectangle. Use the same scene and selector rules as instance iteration. Only scalar selectors are supported.
- The collision pass runs after linear movement and before End Step. It checks active linked actors in scene order, resolves target ancestors and uses the inherited event table for the source. It checks each direction separately. Destruction or movement can affect the reverse check. New actors spawned during the pass join on the next pass.
- The mask override takes precedence over the displayed sprite. Bounds include the origin, scale and rotation. Precise masks use packed MSB-first rows and the current frame. The narrow phase samples world pixel centers. Fractional coordinates, rotated shapes and ordering with multiple simultaneous contacts still need Android comparisons. Solid rollback, tile collisions and physics response remain unfinished.

The diagnostics use the original glass collision handler with a wrecking ball at the exact edge and one pixel inside. A second fixture invokes the original hologram platform alarm with the character mask at two positions and checks State and Speed. These checks use the existing external data package.
