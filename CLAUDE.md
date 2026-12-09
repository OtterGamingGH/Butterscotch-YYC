# Butterscotch-YYC guidance for Claude Code

@AGENTS.md

The shared instructions above include the English-language convention, platform boundaries, and source publishing rules. Read the [development handoff](docs/DEVELOPMENT.md) before touching the startup, renderer, or YYC bridge. Use the [native runtime notes](native-yyc/README.md) when working on the build and diagnostic suite.

## Start a session

1. Inspect the worktree and read the files relevant to the request. Preserve existing user edits. Treat source, the current build, and fresh logs as the evidence for implementation status.
2. Identify the requested player-visible outcome and the first missing dependency. For original startup, begin at the last verified boot event and follow the original transition. For a menu task, identify the room and object that own the behavior.
3. For investigation with a limited context budget, read individual symbol ranges and the corresponding data and runtime code. Use the generated event map to select the relevant IDs. Keep long disassemblies and capture dumps as local evidence.
4. Keep each change small enough to validate with one concrete event trace, frame, or controller action. If context is compacted, carry forward the supported input hash, the last passing event, and the first unresolved binding.

## Work on the original title flow

- Follow `rmStart` and the selected original boot route. `rmBootUp`, `rmPresents`, `rmPresents2`, and `rmTitleScreen` are useful room and symbol lookups. Verify the transition targets in the actual event code before making assumptions about their order under different conditions.
- Start by tracing the callback out of the verified boot slice. Record the original function, room, event subtype, and required runtime service. A useful milestone is an observed room transition driven by the original event, with a diagnostic trace showing its destination.
- At `rmTitleScreen`, inspect room creation, placed instance creation, and inherited Create, Step, Alarm, and Draw events. Inspect `objTSmenu` and the original action-input path. Add native bindings for the required services while keeping the original game code responsible for state and selection.
- A title milestone requires the authored title room, a visible result from its original draw path, and a real Vita control action that enters a game-selected destination. A static logo capture and a working custom preview menu establish separate pieces of evidence.

## Changes to game data

- Update [the data patcher](tools/data_patcher/patcher.py) in the same change as any modification to how external data is laid out, transformed, or consumed. Follow the shared data-patcher instructions in [AGENTS.md](AGENTS.md).
- Run the patcher from the original APK, then smoke-test the new package with the same revision of the Vita runtime. Check the actual ZIP members and record the affected room, asset, or audio-bank read in the handoff. If this check is blocked, record the missing dependency or test and leave the data change marked unverified.

## Validate and hand off

- Use the supported VitaSDK and input pair. If they are missing, identify the specific missing input. Preserve the hash check and build against a matching copy once available.
- Use Vita3K logs and an actual framebuffer capture for rendering claims. Identify scripted controller input in the test result. Report physical input, hardware timing, or hardware rendering only when tested on a Vita.
- Use English in project notes, comments, and messages about the work. Reference the exact file or symbol when recording a blocker. If an event hits an unimplemented path, record what it reached and which service needs investigation.
- Store durable project facts in the shared guide or the relevant code comment. Keep private captures, crash dumps, extracted binary data, local paths, and developer-specific settings outside committed instructions.
