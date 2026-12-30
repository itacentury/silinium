# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Overview

Silinium is a PS3 module (PRX/SPRX) for Call of Duty: Black Ops 1 (game version 1.13), multiplayer and zombies. It is a fork of T5GSCLoader by iMCSx. It replaces game scripts (GSC/CSC) with files from `/dev_hdd0/tmp/Silinium/{mp,zm}/<mod>`, patches the script checksums so modded hosts can play with others, removes the dvar protections, adds custom GSC functions and contains a host menu (zombies has a part of its options). Written in C99 against the PS3 SDK. There is no test suite; behavior can only be verified on a console. User-facing features and host menu options are documented in `FEATURES.md`; update it with every new or changed feature. The docs describe the commit they are in, without marking what is newer than the latest release: the release notes link to the `FEATURES.md` of their tag. A tag freezes the docs, so what they say about versions must be true on `main` and at a tag.

## Code Style

See @docs/code-style.md for code style and convention rules (applies on every machine). It also holds rules that crash the game when broken (threads, r2 in hooks).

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

`scripts/console.py` drives a PS3 with webMAN MOD (HTTP, FTP) and reads the TTY through the ProDG Target Manager (`ps3ctrl`). `PS3_HOST` names the console (its Target Manager entry is found by the same host), `PS3_GAME` optionally the game folder for webMAN's `/play.ps3`. It does not build; run `uv run build.py release` first.

CI (`.github/workflows/format.yml`) only checks formatting with clang-format 20 over `src/` and ruff over the Python scripts; it does not build, because the PS3 SDK cannot be redistributed. Build and run `uv run build.py format` locally before pushing.

## Commits

Commit messages never get a `Co-Authored-By` trailer (or any other AI attribution line).

## Architecture

All sources are in `src/`: the core (entry, hooks, offsets, helpers) in the root, the features in subfolders. Includes across folders use the path relative to `src/`. What a module does and why is documented in its header or source file, not here: read it before changing the module, and keep it up to date.

- Startup: the patched EBOOT starts the module right before the game's main. `start()` (`main.c`) runs `init_boot()` there, before any game code; a launcher thread waits for the eboot's modules, so import OPDs are resolved, and then runs `init_game()` (`t5.c`).
- `hooks.c` has the script hooks (file replacement, checksums, custom GSC functions).
- `host_menu/host_menu.c` holds the menu's logic and the hooks that also drive other features every frame (`Menu_PaintAll_Hook`, `ClientEndFrame_Hook`).
- In zombies the host menu installs fewer hooks and builds other tabs (`init_zm_menu()`). The ZM main menu is a level of its own (`frontend`) with `cl_ingame` and `sv_running` set, so shared code uses `host_menu_in_game()` / `host_menu_server_running()` instead of the dvars. `host_menu_available()` keeps the menu out of the campaign, which shares the EBOOT.
- The host menu UI is a unity build: `host_menu_ui.c` includes the other UI files and is the only one compiled (`build.py` skips a `.c` that another `.c` includes). A new UI file goes into that include list; what the files share in `host_menu_internal.h` is `static`.
- `offsets.h` holds all game addresses and most of the reverse engineering notes.

`tmp/` holds an example mod for MP and ZM; `docs/` holds the style guide, `building.md` (build, HEN signing, development setup) and `script-loading.md` (script checksums; mostly iMCSx's original T5GSCLoader text, keep that part unchanged).

## Memory budget

The module's segments take 64 KB pages from the game's budget, and system modules the game can't load from the rest may crash it.

- Avoid large static buffers. Compare the `segment` lines of `build.py` before and after a change; it warns above `EXPECTED_PAGES` and fails above `MAX_MODULE_PAGES`. The measurements behind them are in its comments.
- Files whose code rarely runs go into `SIZE_OPTIMIZED` in `build.py` (`-Os` in release builds), new files get `-O2` by default. The linker keeps unused functions.
