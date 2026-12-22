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

# Reversing
Everything is identical on `XBOX` and `PC`, you can easily adapt for these platforms.

## Opcodes Checksum

The game load and compile scripts each time that a game is started or joined (host or client). Each game scripts will be compiled and will become opcodes, Each opcodes will pass in order through few instructions that will compute a checksum:

```
00596FC4    lwz   r10, 8(r4)    # Load the checksum from struct
00596FCC    slwi  r12, r10, 5   # Shift left by 5 bits (r10 << 5)   
00596FD0    subf  r6, r10, r12  # Substract checksum from the shifted checksum 
00596FD4    add   r5, r6, r21   # Add opcode value to checksum
00596FD8    stw   r5, 8(r4)     # Write checksum to struct
```

The lastest game script loaded is always the map one, right away this one loaded the checksum get copied from the function `Scr_GetChecksum`. On host side the checksum buffer is writed in the GameState that will be sent to clients. On client side, the checksum is read from GameState and compared with the client local value. This is the reason that if you change only a simple character in a GSC you'll not able to join/host with people.

The function signature of `Scr_GetChecksum` on PC is `8B C1 69 C9 38 10 02 00`.

**Note:** The checksum on client scripts (CSC) is computed but never checked on clients.

## Patching Checksum

There is 3 values required for the client check: `checksum`, `programLen`, `substract`.

A struct pointer is passed in `Scr_GetChecksum` and the three values will be copied into it.
I thought about two ways to patch the checksum:

* The first one is to dump the right checksum and just hook `Scr_GetCheckum` to pass the right one after you edited a script, simple and works well. But you'll need to dump each checksum for each map and gamemodes, since the checksum is based on opcodes, a gamemode or a map will also load his own script, so **you'll have to dump ~900 different value** to be able to play on each map/modes in multiplayer.

* The second way is to load custom game scripts, **after the load of the main map script** which is the latest before the copy of the checksum, by this way we can **save the valid checksum** just-in time and replace it in `Scr_GetChecksum_Hook` when our custom game scripts have been loaded.

I used the second one to don't need to worry about dumping checksums per map/gamemodes, **we can auto patch it** like this. Of course this way require additionnal hooks and code.

**Update:** the loader now replaces stock scripts instead of adding new ones. Replaced scripts are compiled before the map script, so the checksum saved after the map script would already be modified. The loader therefore uses the first way with the precomputed tables from InfinityOps ([src/checksums.c](src/checksums.c), 11 ZM and 312 MP entries, keyed by `jenkins_hash(mapname)` and `jenkins_hash(g_gametype)`). A map/gametype combination that is not in the tables keeps the real checksum, so other players can't join it. The tables only hold `checksum` and `programLen`. `substract` still matters: with the value from the modded compile, clients lose the connection while loading the map ("connection to host interrupted"). The loader therefore sends `substract = 0`, the same value InfinityOps sends (it leaves the zeroed buffer of the caller untouched).

## Calling C functions

I made a quick exemple to show how to call C functions from game script.
You just have to make your function, and return his opd pointer from `Scr_GetFunction`, like i did for `setMemory` with hex strings. If you want to make your own function working with an entity like `self` ahead the function you need to hook `Scr_GetMethod` and use the second argument of this function (type) to return the according opd.

The built-in functions are listed in [FEATURES.md](FEATURES.md#gsc-functions).

## Why I made this now?

I made it for some people few months ago, to help and having some memories times by doing C and PPC. Then someone release his own with closed source when he heard that i made it.

Recently, by cleaning my desktop i came across that folder, I said to myself it would be a cool to share this, maybe some people are curious about how game scripts check is made.

Maybe this code will be useful to someone, who knows?



# License
Silinium is licensed under the GNU General Public License v3.0, see [LICENSE](LICENSE). Credits are in [CREDITS.md](CREDITS.md).
