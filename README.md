# Silinium

Silinium by Century is a PS3 module for Call of Duty: Black Ops 1 (multiplayer and zombies). It loads custom game scripts, lets modded hosts play with others by patching the script checksums, and adds a host menu and protections (zombies has a part of them).

It is a fork of [T5GSCLoader](https://github.com/iMCSx/T5GSCLoader) by iMCSx.

| MAIN | PATCHES |
|---|---|
| [![Host menu: MAIN tab](docs/images/host-menu-main.jpg)](docs/images/host-menu-main.jpg) | [![Host menu: PATCHES tab](docs/images/host-menu-patches.jpg)](docs/images/host-menu-patches.jpg) |
| **ACCOUNT** | **PLAYERS** |
| [![Host menu: ACCOUNT tab](docs/images/host-menu-account.jpg)](docs/images/host-menu-account.jpg) | [![Host menu: PLAYERS tab](docs/images/host-menu-players.jpg)](docs/images/host-menu-players.jpg) |

## Features
* [Mod loader](FEATURES.md#mod-loader): replaces game scripts with the files of a mod and patches their checksums, and shows a notification once Silinium is loaded (MP and ZM).
* [No region lock](FEATURES.md#no-region-lock-for-the-german-version): lets the German version (BLES01033) play zombies with all other versions (not yet tested on console).
* [GSC functions](FEATURES.md#gsc-functions): `setmemory` and `callkeyboard` for the scripts of a mod.
* [Host menu](FEATURES.md#host-menu): host options, patches, account tools and player management (MP; ZM with [fewer options](FEATURES.md#host-menu-in-zombies)).
* [Always on in multiplayer](FEATURES.md#always-on-in-multiplayer): host protections, the wager HUD fix (`xblive_wagermatch`), no restrictions on class names and the clan tag, variable zoom, no forfeit when all opponents leave, your own playercard in the killcam and friends menu fix.
* [Anti-Freeze](FEATURES.md#anti-freeze): blocks the "Freeze PS3" options of RTM tools (MP and ZM).

All features and options are described in [FEATURES.md](FEATURES.md).

## Install
You need Black Ops 1 with game version 1.13 on a PS3 with CFW or PS3HEN. Download the files from the [latest release](https://github.com/itacentury/silinium/releases/latest) and copy them to the console, e.g. over FTP:

| Console | Mode | File | Copy to |
|---|---|---|---|
| CFW | both | `Silinium.sprx` | `/dev_hdd0/tmp/Silinium.sprx` |
| CFW | multiplayer | `EBOOT.BIN` | `/dev_hdd0/game/<Title-ID>/USRDIR/EBOOT.BIN` |
| CFW | zombies | `EBOOT_ZM.BIN` | `/dev_hdd0/game/<Title-ID>/USRDIR/EBOOT.BIN` (renamed) |
| PS3HEN | both | `Silinium_hen.sprx` | `/dev_hdd0/tmp/Silinium.sprx` (renamed) |
| PS3HEN | multiplayer | `EBOOT_HEN.BIN` | `/dev_hdd0/game/<Title-ID>/USRDIR/EBOOT.BIN` (renamed) |
| PS3HEN | zombies | `EBOOT_ZM_HEN.BIN` | `/dev_hdd0/game/<Title-ID>/USRDIR/EBOOT.BIN` (renamed) |

> [!NOTE]
> This README and [FEATURES.md](FEATURES.md) match the branch or tag you are viewing; `main` can be ahead of the latest release. The notes of each [release](https://github.com/itacentury/silinium/releases) link to the feature list of that version.

Back up the original `EBOOT.BIN` first. Multiplayer and zombies are separate programs with their own EBOOT, and both are installed as `EBOOT.BIN`, so only one of them can be installed at a time. With the multiplayer one, Silinium does not load in zombies and mods in the `zm` folder have no effect.

The campaign is the same program as zombies. With the zombies EBOOT Silinium is active there too, and a mod in the `zm` folder also replaces the scripts the campaign loads from the same path.

## Mods
A mod is a folder with game scripts in `/dev_hdd0/tmp/Silinium/mp` (multiplayer) or `/dev_hdd0/tmp/Silinium/zm` (zombies, needs [its own EBOOT](#install)). An empty `.mod` file with the same name next to it enables the mod:

```
/dev_hdd0/tmp/Silinium/mp/
├── welcome.mod
└── welcome/
    └── maps/mp/gametypes/_clientids.gsc
```

* **Replacing scripts:** each file replaces the game script (GSC/CSC) with the same path, here `maps/mp/gametypes/_clientids.gsc`. The game starts the replaced scripts itself, there is no `main.gsc` entry point. New files are loaded when a replaced script includes them. Other rawfiles such as `.cfg` files, string tables or menus are not replaced.
* **Lowercase names:** folder and file names inside the mod must be lowercase, because the game requests them that way and the PS3 HDD is case-sensitive.
* **One mod at a time:** keep only one `.mod` file per mode. With several, the alphabetically first one is used and a warning is logged. You can switch the mod in the lobby with the host menu (SETTINGS → Change Mod, see [FEATURES.md](FEATURES.md#host-menu)), which renames the `.mod` files for you.
* **Hosting and joining:** server scripts (GSC) are only replaced in games you host. In someone else's game the stock ones are kept, so a broken server script or a missing checksum entry can't stop you from joining. Client scripts (CSC) run on every console and are always replaced.

[`tmp/Silinium`](tmp/Silinium) has an example for each mode: MP replaces `maps/mp/gametypes/_clientids.gsc`, ZM replaces `maps/_zombiemode_user.gsc` (an empty stub in the stock game that every zombies map calls; this example is not yet tested on console).

How the game checks its scripts, how the checksum is patched and how to add GSC functions is described in [docs/script-loading.md](docs/script-loading.md), most of it written by [iMCSx](https://github.com/iMCSx) for T5GSCLoader.

## Build
With the PS3 SDK (`SCE_PS3_ROOT` must point to it) and [uv](https://docs.astral.sh/uv/) installed:

```
uv run build.py release
```

The HEN build, formatting and the development setup are described in [docs/building.md](docs/building.md), publishing a release in [RELEASING.md](RELEASING.md).

## License
Silinium is licensed under the GNU General Public License v3.0, see [LICENSE](LICENSE). Credits are in [CREDITS.md](CREDITS.md).
