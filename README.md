# Silinium

Silinium by Century is a PS3 module for Black Ops 1 that allows you to load custom game scripts, call C functions from them and makes it possible to connect to other players by patching client/server checksum. It is a fork of [T5GSCLoader](https://github.com/iMCSx/T5GSCLoader) by iMCSx.

| MAIN | PATCHES |
|---|---|
| [![Host menu: MAIN tab](docs/images/host-menu-main.jpg)](docs/images/host-menu-main.jpg) | [![Host menu: PATCHES tab](docs/images/host-menu-patches.jpg)](docs/images/host-menu-patches.jpg) |
| **ACCOUNT** | **PLAYERS** |
| [![Host menu: ACCOUNT tab](docs/images/host-menu-account.jpg)](docs/images/host-menu-account.jpg) | [![Host menu: PLAYERS tab](docs/images/host-menu-players.jpg)](docs/images/host-menu-players.jpg) |

## Build
`build.py` calls the PS3 toolchain directly. Run it from the repo root with [uv](https://docs.astral.sh/uv/) (`uv run build.py`) or any Python 3.12+ (`python build.py`), on Windows from any shell:

```
uv run build.py release       # or: debug (default), clean, format
uv run build.py release hen   # also sign Silinium_hen.sprx for PS3HEN
```

`SCE_PS3_ROOT` must point to the SDK. Outputs are `bin/<config>/Silinium.prx` and `.sprx`.
On Linux the SDK needs a `host-linux` toolchain, or run the Windows tools through Wine: `PS3_HOST_DIR=$SCE_PS3_ROOT/host-win32 PS3_TOOL_WRAPPER=wine uv run build.py release`.

Publishing a release is described in [RELEASING.md](RELEASING.md).

### HEN
The code is the same for CFW and PS3HEN, only the signature differs: HEN does not load fake-signed SELFs. `uv run build.py release hen` additionally signs `bin/release/Silinium_hen.sprx` with [scetool](https://github.com/naehrwert/scetool) (retail APP SELF, key revision 4, like the HEN build of InfinityOps). scetool and its keys are not part of the repo. Keep the keys outside the repo and point `PS3` at their folder; `data/` in the repo root (scetool's default) is gitignored as a fallback. Set `SCETOOL` to the binary if it is not on `PATH`. It is not run through `PS3_TOOL_WRAPPER`; for a Windows scetool under Wine use e.g. `SCETOOL="wine scetool.exe"`. Relative paths in `SCETOOL` and `PS3` resolve from the repo root, where `build.py` runs scetool.

HEN also needs a signed EBOOT that loads the SPRX. Create one from the CFW SPRX loader EBOOT with [`tools/hen_eboot.py`](https://github.com/itacentury/bo1-re/blob/main/tools/hen_eboot.py) from [bo1-re](https://github.com/itacentury/bo1-re). Run it from a bo1-re clone, because it imports other scripts from the same `tools/` folder. It also signs with scetool and uses the same `SCETOOL` / `PS3` setup as `uv run build.py release hen`. In Git Bash set `MSYS_NO_PATHCONV=1`, otherwise the `/dev_hdd0/...` path gets rewritten. For example:

```
python3 tools/hen_eboot.py path/to/cfw/EBOOT_MP.BIN /dev_hdd0/tmp/Silinium.sprx -o EBOOT_MP.BIN
```

Then copy `Silinium_hen.sprx` to the path baked into the EBOOT (here `/dev_hdd0/tmp/Silinium.sprx`).

### Formatting
The sources are formatted with clang-format 20 (`.clang-format`, checked by CI with that version; other versions format differently). Run `uv run build.py format` before committing; it refuses to run with another clang-format version. Set `CLANG_FORMAT` if version 20 is not the first `clang-format` on `PATH` (e.g. `CLANG_FORMAT=clang-format-20`). Python scripts are formatted and linted with [ruff](https://docs.astral.sh/ruff/) (`ruff.toml`); `uv run build.py format` runs it through `uvx` when [uv](https://docs.astral.sh/uv/) is installed, or run `uvx ruff@0.17.8 format && uvx ruff@0.17.8 check` yourself. The ruff version is pinned like clang-format's (in `ruff.toml`, `build.py` and the CI workflow), because its formatting changes between versions. ruff also formats ` ```python ` code blocks in the Markdown files, and CI checks them.
CI (`.github/workflows/format.yml`) only checks the formatting (clang-format and ruff). It does not build, because the PS3 SDK cannot be redistributed, so build locally before pushing.

## Usage
Create a folder in `/dev_hdd0/tmp/Silinium/mp` or `/dev_hdd0/tmp/Silinium/zm`. Beside your created folder create a .mod file that has the same name as your mod to enable it. Keep only one `.mod` file per folder: with several, the alphabetically first one is used and a warning is logged. In multiplayer you can also switch the mod in the lobby with the host menu (SETTINGS → Change Mod, see [FEATURES.md](FEATURES.md#host-menu)), which renames the `.mod` files for you.

Files in the mod folder **replace the game scripts (GSC/CSC) with the same path**, like InfinityOps does with `/dev_hdd0/tmp/raw`. For example `/dev_hdd0/tmp/Silinium/mp/welcome/maps/mp/gametypes/_clientids.gsc` replaces `maps/mp/gametypes/_clientids.gsc`. Only scripts the game loads through `Scr_LoadRawFile_FastFile` are replaced; other rawfiles such as `.cfg` files, string tables or menus are not. The game loads and starts the replaced scripts itself, so there is no `main.gsc` entry point anymore. New files are loaded too when a replaced script includes them.

Server scripts (GSC) are only replaced in games you host. When you join someone else's game, your console compiles them only to check the checksum against the host's and never runs them, so the stock scripts are kept there and a broken mod or one without a checksum entry can't stop you from joining. Client scripts (CSC) run on every console and are always replaced.

The game requests scripts by their canonical name (lowercase, with `/` as separator) and the PS3 HDD is case-sensitive, so folder and file names in the mod must be lowercase.

The tmp directory has an example for each mode: MP replaces `maps/mp/gametypes/_clientids.gsc`, ZM replaces `maps/_zombiemode_user.gsc` (an empty stub in the stock game that every zombies map calls; this example is not yet tested on console).

## Features
* [Mod loader](FEATURES.md#mod-loader): replaces game scripts with the files of a mod and patches their checksums (MP and ZM).
* [GSC functions](FEATURES.md#gsc-functions): `setmemory` and `callkeyboard` for the scripts of a mod.
* [Host menu](FEATURES.md#host-menu): host options, patches, account tools and player management (MP only).
* [Always on in multiplayer](FEATURES.md#always-on-in-multiplayer): host protections, the wager HUD fix (`xblive_wagermatch`), no restrictions on class names and the clan tag, variable zoom, friends menu fix and notifications.
* [Anti-Freeze](FEATURES.md#anti-freeze): blocks the "Freeze PS3" options of RTM tools (MP only).

All features and options are described in [FEATURES.md](FEATURES.md).

## Development
VS Code is used for this project, you can also use Visual Studio if you prefer but you'll need to created a new solution using the VSIX from the SDK and make sure to don't forget to include the required libraries `libc.a libfs_stub.a liblv2_stub.a`.

[`data/mp/stats_ddl.txt`](https://github.com/itacentury/bo1-re/blob/main/data/mp/stats_ddl.txt) in bo1-re is a dump of the MP stats DDL, the layout the stats offsets come from (bo1-re generates `include/bo1_mp/stats.h` from it). Its byte and bit offsets count from `T5_Stats_Base + 0x28`, bits from the lowest one. Arrays with an enum are indexed by the position in that enum, listed at the end of the file.

For a better experience with VS Code and use the tasks:

* Install the clangd extension. `Build Debug/Release` writes the `compile_commands.json` it reads the SDK include paths and flags from, so build once after cloning or moving the SDK.
* [uv](https://docs.astral.sh/uv/) (runs `build.py`).
* clang-format 20 for the `Format All` task, e.g. from the [LLVM 20 release](https://github.com/llvm/llvm-project/releases) or `pip install "clang-format==20.*"`. Set `CLANG_FORMAT` to its path if another version comes first on `PATH`.

You can now open `Silinium.code-workspace` in VS Code and press `Ctrl+Shift+B` to pick a task: `Build Debug/Release`, `Build Debug/Release (HEN)`, `Clean` or `Format All` (formats all sources in `src/` with clang-format).

The outputs made with a custom `printf` can be seen in Target Manager on "Console Output" menu.

## Script loading
How the game checks its scripts, how the checksum is patched and how to add GSC functions is described in [docs/script-loading.md](docs/script-loading.md), most of it written by [iMCSx](https://github.com/iMCSx) for T5GSCLoader.

# License
Silinium is licensed under the GNU General Public License v3.0, see [LICENSE](LICENSE). Credits are in [CREDITS.md](CREDITS.md).
