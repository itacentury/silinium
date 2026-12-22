# Silinium

Silinium by Century is a PS3 module for Black Ops 1 that allows you to load custom game scripts, call C functions from them and makes it possible to connect to other players by patching client/server checksum. It is a fork of [T5GSCLoader](https://github.com/iMCSx/T5GSCLoader) by iMCSx.

| MAIN | PATCHES |
|---|---|
| [![Host menu: MAIN tab](docs/images/host-menu-main.jpg)](docs/images/host-menu-main.jpg) | [![Host menu: PATCHES tab](docs/images/host-menu-patches.jpg)](docs/images/host-menu-patches.jpg) |
| **ACCOUNT** | **PLAYERS** |
| [![Host menu: ACCOUNT tab](docs/images/host-menu-account.jpg)](docs/images/host-menu-account.jpg) | [![Host menu: PLAYERS tab](docs/images/host-menu-players.jpg)](docs/images/host-menu-players.jpg) |

## Build
With the PS3 SDK (`SCE_PS3_ROOT` must point to it) and [uv](https://docs.astral.sh/uv/) installed:

```
uv run build.py release
```

The HEN build, formatting and the development setup are described in [docs/building.md](docs/building.md), publishing a release in [RELEASING.md](RELEASING.md).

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

## Script loading
How the game checks its scripts, how the checksum is patched and how to add GSC functions is described in [docs/script-loading.md](docs/script-loading.md), most of it written by [iMCSx](https://github.com/iMCSx) for T5GSCLoader.

# License
Silinium is licensed under the GNU General Public License v3.0, see [LICENSE](LICENSE). Credits are in [CREDITS.md](CREDITS.md).
