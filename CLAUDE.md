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

All sources are in `src/`: the core (entry, hooks, offsets, helpers) in the root, the
features in subfolders. Includes across folders use the path relative to `src/`. What a
module does and why is documented in its header or source file, not here: read it before
changing the module, and keep it up to date.

- Startup: the patched EBOOT starts the module right before the game's main. `start()`
  (`main.c`) runs `init_boot()` there, before any game code; a launcher thread waits for
  the eboot's modules, so import OPDs are resolved, and then runs `init_game()` (`t5.c`).
- `hooks.c` has the script hooks (file replacement, checksums, custom GSC functions).
- `host_menu/host_menu.c` holds the menu's logic and the hooks that also drive other
  features every frame (`Menu_PaintAll_Hook`, `ClientEndFrame_Hook`).
- The host menu UI is a unity build: `host_menu_ui.c` includes the other UI files and is
  the only one compiled (`build.py` skips a `.c` that another `.c` includes). A new UI file
  goes into that include list; what the files share in `host_menu_internal.h` is `static`.
- `offsets.h` holds all game addresses and most of the reverse engineering notes.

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
