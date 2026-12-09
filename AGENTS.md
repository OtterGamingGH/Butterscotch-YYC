# Instructions for coding agents

These instructions apply throughout the repository. Start with the [README](README.md) for user-facing status and the [development handoff](docs/DEVELOPMENT.md) for the architecture, inputs, and verification procedure.

## Language and writing

- Use English for new documentation, code comments, logs, configuration help, commit messages, and GitHub discussion.
- Preserve identifiers and literal values from the original game exactly, including GML symbols, room names, asset names, and string encodings. Preserve the game's translations and language choices. The English convention applies to development materials.
- Explain changes in terms of features a player or maintainer can verify. Include the tested build, test environment, and observed result when claiming a fix. Say when a result has been checked only in Vita3K or only on hardware.

## Project goals and scope

- The target is Sonic Triple Trouble 16-Bit 1.2.8 for PS Vita. Execute the original compiled ARM32 YYC game handlers through native runtime bindings. Keep the existing standalone execution path free of a runtime dependency on soLoader, YoYo Loader, or the Android GameMaker runner.
- Preserve the original game's title sequence, menus, and gameplay behavior by running its original handlers and using its authored room and asset data. The custom menu in the current build is a preview and diagnostics entry point. Describe it as such until the original title and menu flow has been verified.
- Keep the VPK named `Butterscotch-YYC.vpk`, the installed title `Sonic Triple Trouble 16-bit`, and title ID `STYP00002`. Keep external game data at `ux0:data/stt-yyc/assets/` and saves under `ux0:data/SonicSaves/`. Test save changes with an isolated, temporary file.
- Ship source and the existing LiveArea and manual packaging assets in this repository. Keep the external game data, original APK and Android libraries, generated code extracted from the game binary, prebuilt executables, VPKs, logs, captures, and dumps outside Git. Keep any working dependencies and generated output in the local build environment.
- Use art from the supplied APK or `game.droid` for LiveArea changes, with the existing source assets as the baseline. Preserve the LiveArea layout and encoding unless the task calls for a change.

## Working with the runtime

- Locate the game's exact handler in the generated event map and check its owner, subtype, and inherited calls. Distinguish an address known to the registry from an event that can actually execute. Many handlers are mapped and only a subset have executable bindings.
- Preserve the supported runner hash checks, ARM instruction and relocation assumptions, soft-float calling convention, and the 16-byte value layout. Check argument registers, stack arguments, return values, and ownership when adding a bridge. Update the generator or bridge source and regenerate the build.
- Audit original branch targets and PC-relative references before binding a handler. Keep unsupported branches visible through `unexpected_call`. Avoid fabricated return values for unsupported calls. Where a narrow bridge is intentional, document its accepted inputs and the game event that exercises it.
- Reuse the Butterscotch parser, event tables, and instance storage. Preserve event order, room-transition timing, and cleanup when an operation fails. Reuse the native GXM path in `graphics.c` for scene rendering.
- Keep art and audio fidelity as a baseline for performance work. Compare the same scene, camera, inputs, and settings before and after a change. Treat emulator timing as emulator timing and use hardware measurements for Vita frame-rate claims.

## Keep the data patcher current

- Whenever a change affects external data, update the [data patcher](tools/data_patcher/patcher.py) and the affected generation code in the same change. This includes changes to expected files or paths, GameMaker container edits, resource IDs, atlas headers or formats, texture policy, audio bank layout, localization data, and generated configuration.
- Generate a new ZIP from the supported original APK. Check the ZIP inventory and test the runtime against that freshly generated pack rather than an older local copy. When changing a layout or asset transformation, verify that the packaged runtime reads the new output before calling the change complete.
- Document intentional format changes and any requirement to regenerate an existing user's data. Keep the patcher source, input checks, and dependency list in Git. Keep APKs and generated data ZIPs external.

## Build, verify, and publish

- Use the build invocation in the [development handoff](docs/DEVELOPMENT.md#reproducible-build) and inspect the VPK built by that invocation. Record the input version, build revision, and environment for runtime checks.
- Test the affected behavior through its normal entry point. Keep the optional diagnostic suite working and use it to check existing event, renderer, audio, and save regressions. Each new claim should identify the specific event, screen, rendered frame, or input transition observed.
- When debugging, save the first failing log, the affected room and event, and reproducible inputs before changing code. For a black screen, check room execution, submission, and framebuffer output independently.
- Preserve the README's unfinished status while the original flow and playable levels are pending. Publish only what the user asks to share. Review the Git diff for generated code, binaries, assets outside the authorized LiveArea and manual, and unrelated changes.
- In the handoff for a change, state the files changed, the commands or scenarios checked, and any remaining binding or test gap. Keep transient investigation details out of the public README.
