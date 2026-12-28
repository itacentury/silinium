# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Overview

Silinium is a PS3 module (PRX/SPRX) for Call of Duty: Black Ops 1 (game version 1.13),
multiplayer and zombies. It is a fork of T5GSCLoader by iMCSx. It replaces game scripts (GSC/CSC)
with files from `/dev_hdd0/tmp/Silinium/{mp,zm}/<mod>`, patches the script
checksums so modded hosts can play with others, removes the dvar protections, adds
custom GSC functions and contains a host menu (MP only). Written in C99 against
the PS3 SDK. There is no test suite; behavior can only be verified on a console.
User-facing features and host menu options are documented in `FEATURES.md`; update it
with every new or changed feature. The docs describe the commit they are in, without marking
what is newer than the latest release: the release notes link to the `FEATURES.md` of their tag.
A tag freezes the docs, so what they say about versions must be true on `main` and at a tag.

## Code Style

See @docs/code-style.md for code style and convention rules (applies on every machine).

## Commands

`SCE_PS3_ROOT` must point to the PS3 SDK.

```bash
uv run build.py [debug|release|clean]   # build; output bin/<config>/Silinium.sprx (debug defines SILINIUM_DEBUG)
uv run build.py release hen             # additionally sign Silinium_hen.sprx with scetool
uv run build.py format                  # clang-format -i over src/ (requires version 20, CLANG_FORMAT overrides the command), plus ruff on Python via uvx
uv run scripts/release.py <tag>         # build both SPRX of a tag + fetch the EBOOTs into dist/<tag>/ (see RELEASING.md)
uvx ruff@0.17.8 format && uvx ruff@0.17.8 check  # format / lint the Python scripts (ruff.toml, version pinned)
uv run scripts/console.py run --until "Host menu: display"  # exit the game, upload bin/release/Silinium.sprx, start BO1, print the log
uv run scripts/console.py {deploy,quit,start,log,pad}       # the single steps
```

`scripts/console.py` drives a PS3 with webMAN MOD (HTTP, FTP) and reads the TTY through the
ProDG Target Manager (`ps3ctrl`). `PS3_HOST` names the console (its Target Manager entry
is found by the same host), `PS3_GAME` optionally the game folder for webMAN's `/play.ps3`.
It does not build; run `uv run build.py release` first.

CI (`.github/workflows/format.yml`) only checks formatting with clang-format 20
over `src/` and ruff over the Python scripts; it does not build, because the PS3 SDK cannot be redistributed.
Build and run `uv run build.py format` locally before pushing.

## Commits

Commit messages never get a `Co-Authored-By` trailer (or any other AI attribution line).

## Architecture

All sources are in `src/`. The root holds the core (entry, hooks, offsets, helpers); the
features are grouped into subfolders: `host_menu/`, `protection/` (anti_freeze,
anti_god_class, client_command), `party/` (party_map, friend_party, keep_host, np_cache),
`gameplay/` (variable_zoom, last_kill_damage, disable_bomb, killcam_playercard, no_forfeit),
`system/` (voice_chat, video_record) and `tools/` (performance, stats_file). Includes across
folders use the path relative to `src/`.

- `main.c`: module entry. The patched EBOOT starts the module right before the game's
  main; `start()` calls `init_boot()` there, then starts a launcher thread that waits
  until the eboot's modules are loaded (so import OPDs are resolved) and calls `init_game()`.
- `t5.c` / `t5.h`: `init_boot()` detects MP/ZM (`isMultiplayer`) and runs the voice chat
  and video recording removals before any game code. `init_game()` sets the native
  offsets (`init_offsets()`), installs the core hooks (`init_hooks()`), applies
  the instruction patches (`apply_patches()`) and resolves the active mod path.
- `hooks.c`: the core hooks. `Scr_LoadRawFile_FastFile` serves replaced files from
  the mod folder, `Scr_GetChecksum` returns the stock checksums from
  `checksums.c`, `Scr_GetFunction` exposes the custom GSC functions from
  `scrfct.c` (e.g. `setMemory`).
- `host_menu/`: the host menu. `host_menu.c`: logic and its hooks (`PadGetData`,
  `ClientCommand`, `VM_Notify`, ...), installed by `host_menu_init()`. `host_menu_ui.h`
  is the UI's interface; its implementation is split by topic (`host_menu_options.c`:
  menu structure and option callbacks, `host_menu_input.c`: pad input in the menu thread,
  `host_menu_panel.c`: `host_menu_ui_draw`, plus players, stats, mods, list, modal,
  overlay, draw and anim). `host_menu_ui.c` includes and lists these files and is the only
  one compiled (unity build, `build.py` skips a `.c` that another `.c` includes), so what
  they share in `host_menu_internal.h` is `static`: compiled one by one, the module took a
  page more. A new UI file goes into that include list.
- `np_cache.c`: caches `sceNpBasicGetFriendPresenceByNpId` on the main thread, which the
  friends menu calls per friend per frame (it stalled the host's server).
  `performance.c`: Show Performance overlay, frame and server wait times via the
  `SV_WakeServer` / `SV_WaitServer` hooks (all MP only).
- `voice_chat.c`: removes voice chat (MP and ZM): the voice init no longer loads libvoice,
  the cellVoice import stubs return 0 and the chat restriction flag stays set. Applied
  from `init_boot()`, before the game's main, so it always precedes the voice init.
- `video_record.c`: no longer loads the video recording module cellRec (sysmodule 0x35,
  MP only), whose recording paths look unreachable in the retail game; its stubs return 0.
- `party_map.c`: sends the map / gametype picked in the select menus the host menu
  opens to the party (playlist rotation and switch) and handles the wager gametypes
  (MP only, driven from `Menu_PaintAll_Hook`).
- `friend_party.c`: Friends As Party, shows PSN friends in the party color by hooking
  `CG_IsPartyMember` (MP only, friends list refreshed from `Menu_PaintAll_Hook`).
- `keep_host.c`: part of Force Host, keeps the local player host of the lobby. Skips the
  host's own search for a better host (`Party_StartHostMigration`) and votes for the local
  player when a member starts a migration (`Party_SendNomination`; MP only), but only if
  the good-host check (0x697B20) passes, because `Party_StayHost` ends the lobby after a won
  vote if it fails. `force_host()` in `host_menu_options.c` skips its NAT type, bandwidth
  and allow-host checks, and the migration `SV_ServerThread` starts when most players lag
  out. The host ratio and a running Demonware connection are still checked. Also runs Force
  Host Migration: as a member it starts a migration and votes for the local player, for 10
  seconds at most. A host with Force Host announces it to a public lobby with its own
  party message (`0siliniumhost`) while the good-host check passes; a member that got it
  doesn't start the migration.
- `variable_zoom.c`: keeps each player's variable zoom level per weapon across
  respawns for the whole match (MP host only, hooks `PM_UpdateVariableZoom` and
  `G_GivePlayerWeapon`, cleared by its `G_InitGame` hook when a new map loads).
- `last_kill_damage.c`: One-Shot Sniper Last Kill, hooks the GSC builtin
  `finishPlayerDamage` and raises the damage parameter on the script stack for the
  last kill of SnD / TDM / FFA (MP host only).
- `disable_bomb.c`: Disable Bomb, hooks `Player_UpdateCursorHints` and drops the usable
  entity it picked if that is a plant trigger, so nobody can plant (MP host only). Search
  and Destroy only: Demolition defuses with the plant trigger.
- `killcam_playercard.c`: shows the killer's own playercard in the killcam through the dvar
  `killcam_final` (MP only, driven from `Menu_PaintAll_Hook`); the host sends it to every
  client on the `begin` notify.
- `no_forfeit.c`: keeps a match running without opponents. Answers the script notify
  "forfeit in progress" with "abort forfeit" in the next `ClientEndFrame_Hook` and drops
  the countdown's `announcement` (MP host only, driven from the host menu's hooks). Also
  sets `level.maxPlayerCount` to 1, or One in the Chamber ends with one player alive.
- `stats_file.c`: Save/Load Stats files (`/dev_hdd0/tmp/Silinium/stats/<name>.bin`),
  also loads the raw stats dumps of the Inphect Package.
  `notify.c`: PS3 notifications through webMAN, over the game's `sys_net` import stubs.
- `offsets.h`: all game addresses (`T5_<Name>` / `T5_<Name>_ZM`).
- `defines.h`: the `t5nd` / `t5nhd` / `t5ni` / `t5nmi` declaration macros and game
  structs.
- `script_fields.c`: finds fields of server script objects by name. Their ids only exist
  while the scripts compile, so it hooks `SL_TransferToCanonicalString` (MP only).
- `cshook.c`: iMCSx's hook library. `utils.c`: `sys_dbg_process_write`,
  `apply_instruction_patch` and helpers. `printf.c`: own `printf`, the module is
  linked with `-nodefaultlibs`.

`tmp/` holds an example mod for MP and ZM; `docs/` holds the style guide,
`building.md` (build, HEN signing, development setup) and `script-loading.md` (script
checksums; mostly iMCSx's original T5GSCLoader text, keep that part unchanged).

## Key conventions

- Game functions that format with `va()` (the `Dvar_Set*` setters among them) take a
  thread-local buffer through `Sys_GetValue` and crash on the module's own threads (the
  host menu thread included). Queue such work from the menu thread and run it in
  `Menu_PaintAll_Hook`.
- Every new address needs an MP and a `_ZM` offset in `offsets.h`, or is
  explicitly MP-only (`t5nmi` / `t5nmhi`). Code must not run MP-only natives in
  zombies.
- New hooks are declared with `t5nhd` in the module header, initialized with
  `t5nhi` / `t5nmhi` and installed with `cs_hook_install` in the module's init
  (`init_hooks()` or `host_menu_init()`).
- Test-only code, such as host menu options to check a UI change (DEBUG tab), goes behind
  `#ifdef SILINIUM_DEBUG`, so release builds and their page budget stay unchanged.
- A CTR hook's prehook (`cshook.c`) saves r2 in the TOC save slot (`0x28(r1)`) of the
  frame it is entered with. If game code the module calls reaches a hooked function
  through tail calls, that is the module's frame: the saved TOC is lost and r2 points at
  the game's TOC after the call. Restore r2 like `start_host_migration` in `keep_host.c`
  (`Party_StartHostMigration` tail-calls into `Party_SendNomination`).
- Code patches always go through `InstructionPatch` / `apply_instruction_patch`,
  which checks the original instruction first.
- Folder and file names inside a mod must be lowercase (the game requests canonical
  names, the PS3 HDD is case-sensitive). The mod folder's own name comes from the
  `.mod` file and may have capitals.
- Many offsets and game function names are reverse engineered (the
  [bo1-re](https://github.com/itacentury/bo1-re) repository holds that work). Mark unconfirmed findings in comments
  instead of presenting them as facts.
- Documentation comments use Doxygen (Javadoc style `/** */`, `///<` for fields), see
  the Documentation comments section of `docs/code-style.md`.
- The module's segments take memory in 64 KB pages from the game's budget. Avoid
  large static buffers. The game loads system modules at runtime from what is left
  (sysmodule loader 0x565718); one that doesn't fit fails with ENOMEM (`0x80010004` in
  the log). Measured in MP: libvoice (0x46) and cellRec (0x35) took 128 kB each and only
  one fit, so cellRec always failed; growing the module made libvoice fail too, and the
  game then crashed in its voice code. `voice_chat.c` and `video_record.c` now skip both
  loads. With 2 text + 2 data pages 248 kB were free in the main menu; 1, 2 and 3 extra
  pages still booted with 184, 116 and 56 kB left (a match, the store's NP commerce module
  0x44 and ZM were not measured). The module takes 2 text + 2 data pages now, so about
  248 kB should be free (not measured). `build.py` fails the build above
  `MAX_MODULE_PAGES` (7) pages in total and warns above `EXPECTED_PAGES`. The release
  build has 0x1FAA0 bytes of text in 2 pages (`segment 0`, only 0x560 = 1376 bytes left)
  and 0x18654 bytes of data in 2 pages (`segment 1`), so 4 of 7 pages are used.
  A slot of the hook tables (`MAX_HOOKS_FUNCTIONS`) takes 88 bytes of text. Files whose
  code rarely runs go into `SIZE_OPTIMIZED` in `build.py` (`-Os` in release builds), new
  files get `-O2` by default. Compare the `segment` lines of `build.py` before and after a
  change. The linker keeps unused functions, and a libc function not used before gets
  linked in (`strstr` added about 700 bytes).
  The debug build (`-O1 -g`) has 0x20700 bytes of text, 3 pages;
  `-O0` needed 4 code pages and hit the limit. `-g` adds no pages, debug info is not loaded.
