# Plan: remove voice chat entirely

## Goal

Don't load libvoice at all. Its memory then stays in the game's budget, so growth of the
module's segments no longer makes the game's voice load at boot fail with ENOMEM
(`0x80010004`), which crashes the game in its voice code (see CLAUDE.md, `np_cache.c`).
How much it frees is not measured yet: libvoice's segments plus what `cellVoiceInit`
allocates, at least one 64 KB page.

## Findings (MP, from disassembly, unverified on console)

- The voice init (0x56ADF0) loads sysmodule 70 (voice) through 0x565718, then calls
  `cellVoiceInit` and `cellVoiceCreateNotifyEventQueue`. On any failure it returns early
  without setting `T5_Voice_Disabled` (stored at 0x56AEF8 only on success).
- The mic read 0x56B3F8 checks `T5_Voice_Disabled` at 0x56B460 and returns before it
  touches libvoice. Without the flag it loads the port pointer (`lwz r3,0(r3)` at
  0x56B4EC), which is 0 after a failed init: the boot crash seen with a too large module.
- The receive path 0x56AA80 (`cellVoiceWriteToIPort` at 0x56AB08) is guarded by the same
  flag.
- cellVoice calls the flag does not guard, they would jump into unresolved import stubs:
  - 0x56A788 `cellVoiceStop`, 0x56A794 `cellVoiceRemoveNotifyEventQueue`
  - 0x56ABDC `cellVoiceDeletePort`
  - 0x56AF50 / 0x56AF74 / 0x56AF98 `cellVoiceCreatePort`, 0x56AFA4
    `cellVoiceConnectIPortToOPort`, 0x56AFC0 `cellVoiceStart` (inside the init, skipped
    with it)
  - 0x56B31C `cellVoiceCreatePort`, 0x56B334 `cellVoiceConnectIPortToOPort`
  - 0x56B6A4 - 0x56B7C8 `cellVoiceDeletePort` (9 calls)
- Import stubs: `data/mp/imports.csv` and `data/sp_zm/imports.csv` in bo1-re.

## Steps

1. Patch the init so it skips the module load and the voice setup (an `InstructionPatch`
   at its start, or a hook that returns right away).
2. Keep `T5_Voice_Disabled` at 1 for the whole session: extend `voice_chat.c`, whose
   `Voice_SetDisabled` hook already keeps the flag set while Disable Voice Chat is on.
3. Guard or nop every unguarded call site above through `InstructionPatch`; check each
   caller for state it reads afterwards (port ids, the event queue).
4. Find the ZM addresses for all of the above (`T5_<Name>_ZM` in `offsets.h`).
5. Decide: always on, or an option. As an option it only takes effect after a restart,
   because the init runs once at boot before the host menu exists.
6. Update FEATURES.md (and Disable Voice Chat, which becomes redundant when it is on).

## Consequences

- No in-game voice chat on this console: you hear nobody, nobody hears you.
- Disable Voice Chat becomes redundant.
- PS3 system party chat is not affected.

## Verification

- Boot MP and ZM; no `0x80010004` in the log.
- Join and leave matches with players who talk, as host and as client; quit to the XMB.
- Measure the freed memory (`sys_memory_get_user_memory_size` before and after).
