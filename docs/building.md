# Building and development

- [Build](#build)
- [HEN](#hen)
- [Formatting](#formatting)
- [Development](#development)

Publishing a release is described in [RELEASING.md](../RELEASING.md).

## Build
`build.py` calls the PS3 toolchain directly. Run it from the repo root with [uv](https://docs.astral.sh/uv/) (`uv run build.py`) or any Python 3.12+ (`python build.py`), on Windows from any shell:

```
uv run build.py release       # or: debug (default), clean, format
uv run build.py release hen   # also sign Silinium_hen.sprx for PS3HEN
```

- `SCE_PS3_ROOT` must point to the SDK.
- Outputs are `bin/<config>/Silinium.prx` and `.sprx`.
- Debug builds define `SILINIUM_DEBUG`; test options in the host menu's DEBUG tab only exist there. They build with `-O1 -g`: with `-O0` the module took all the pages `build.py` allows. What the Visuals submenu there draws is described [below](#visuals). Dump Contracts writes the contract definitions the game downloaded with its online data to `/dev_hdd0/tmp/Silinium/contracts.info` (multiplayer only, the option only appears in the lobby; not confirmed on a console yet).
- On Linux the SDK needs a `host-linux` toolchain, or run the Windows tools through Wine: `PS3_HOST_DIR=$SCE_PS3_ROOT/host-win32 PS3_TOOL_WRAPPER=wine uv run build.py release`.

## HEN
The code is the same for CFW and PS3HEN, only the signature differs: HEN does not load fake-signed SELFs.

### Module
`uv run build.py release hen` additionally signs `bin/release/Silinium_hen.sprx` with [scetool](https://github.com/naehrwert/scetool) (retail APP SELF, key revision 4, like the HEN build of InfinityOps). scetool and its keys are not part of the repo.

- `PS3`: folder with the keys. Keep them outside the repo; `data/` in the repo root (scetool's default) is gitignored as a fallback.
- `SCETOOL`: the scetool binary, if it is not on `PATH`. It is not run through `PS3_TOOL_WRAPPER`; for a Windows scetool under Wine use e.g. `SCETOOL="wine scetool.exe"`.
- Relative paths in both resolve from the repo root, where `build.py` runs scetool.

### EBOOT
HEN also needs a signed EBOOT that loads the SPRX. Create one from the CFW SPRX loader EBOOT with [`tools/hen_eboot.py`](https://github.com/itacentury/bo1-re/blob/main/tools/hen_eboot.py) from [bo1-re](https://github.com/itacentury/bo1-re). Run it from a bo1-re clone, because it imports other scripts from the same `tools/` folder. It also signs with scetool and uses the same `SCETOOL` / `PS3` setup. In Git Bash set `MSYS_NO_PATHCONV=1`, otherwise the `/dev_hdd0/...` path gets rewritten. For example:

```
python3 tools/hen_eboot.py path/to/cfw/EBOOT_MP.BIN /dev_hdd0/tmp/Silinium.sprx -o EBOOT_MP.BIN
```

For zombies it works the same with the loader EBOOT of campaign and zombies (`EBOOT_SP_ZM.BIN`).

Then copy `Silinium_hen.sprx` to the path baked into the EBOOT (here `/dev_hdd0/tmp/Silinium.sprx`).

## Formatting
Run `uv run build.py format` before committing. It formats the C sources and the Python scripts.

- **C**: clang-format 20 (`.clang-format`). Other versions format differently, so `build.py` refuses to run with them. Set `CLANG_FORMAT` if version 20 is not the first `clang-format` on `PATH` (e.g. `CLANG_FORMAT=clang-format-20`).
- **Python**: [ruff](https://docs.astral.sh/ruff/) (`ruff.toml`), for formatting and linting. `build.py format` runs it through `uvx` when [uv](https://docs.astral.sh/uv/) is installed, or run `uvx ruff@0.17.8 format && uvx ruff@0.17.8 check` yourself. The version is pinned (in `ruff.toml`, `build.py` and the CI workflow), because its formatting changes between versions. ruff also formats ` ```python ` code blocks in the Markdown files.

CI (`.github/workflows/format.yml`) only checks the formatting, with the same versions. It does not build, because the PS3 SDK cannot be redistributed, so build locally before pushing.

The style rules the tools don't enforce are in [code-style.md](code-style.md).

## Development
### VS Code
Install:

* The clangd extension. `Build Debug/Release` writes the `compile_commands.json` it reads the SDK include paths and flags from, so build once after cloning or moving the SDK.
* [uv](https://docs.astral.sh/uv/) (runs `build.py`).
* clang-format 20 for the `Format All` task, e.g. from the [LLVM 20 release](https://github.com/llvm/llvm-project/releases) or `pip install "clang-format==20.*"`. Set `CLANG_FORMAT` to its path if another version comes first on `PATH`.

Then open `Silinium.code-workspace` and press `Ctrl+Shift+B` to pick a task: `Build Debug/Release`, `Build Debug/Release (HEN)`, `Clean` or `Format All`.

### Visual Studio
Visual Studio also works, but needs a new solution created with the VSIX from the SDK. Include the required libraries `libc.a libfs_stub.a liblv2_stub.a libsysutil_stub.a`.

### Log output
The output of the custom `printf` shows up in Target Manager under "Console Output".

### Visuals
The Visuals submenu of the DEBUG tab (debug builds only) draws over the game. Everything in it is off at first. Enemies and Teammates choose whose visuals are drawn, nothing is without one of them; the other options choose what is drawn, for both sides alike.

- **Enemies**: the other team. Without teams everyone else is an enemy.
- **Teammates**: your team, and your own equipment and killstreaks, except for your Chopper Gunner, Gunship, RC-XD and Valkyrie rockets, whose icon would cover the view while you steer them.

Of players:

- **Names**: the name with the distance, which is always white.
- **Earned Killstreaks**: above the name, the icons of the next three killstreaks they can still use, with the number of others. Only in matches you host, the server doesn't send these to the clients.
- **Bones**: the skeleton.
- **Boxes**: a box around the player.
- **View Direction**: a line from the head to where they look.
- **Snap Lines**: a line from the bottom of the view to their feet.
- **Off-Screen Arrows**: for players outside the view an arrow near its edge (up is ahead, down is behind).
- **Weapons**: the icon of the weapon they hold.

Of everything else:

- **Equipment**: planted equipment, grenades and projectiles. Tomahawks are only shown until they land.
- **Explosive Ranges**: lines on the ground where a claymore is set off and the explosion radius of C4, and in yellow where they kill a player with 100 health (without Flak Jacket; too small for Hardcore, where players have 30), up to about 20 m away.
- **Explosive Warnings**: while your body is in the explosion radius of an explosive, also while you steer a rocket or an RC-XD somewhere else, its icon and distance are twice as large and blink in yellow with a "!", and an arrow points to it if it is outside the view. Your own grenades and projectiles except for Valkyrie rockets count as well, those of your team only with friendly fire on, and claymores and C4 of your side never. RC-XDs of enemies warn as well, those of your team only with friendly fire on, and your own never. Flash, concussion, smoke and gas grenades never warn. The warning is shown with either of Enemies and Teammates, whichever side the explosive is from, and also without Equipment and Deployed Killstreaks.
- **Deployed Killstreaks**: turrets, Valkyrie rockets, RC-XDs, helicopters, dogs, care packages, the thrown markers of deliveries, spy planes, counter-spy planes and the planes of Rolling Thunder and Napalm Strike, but not the SR-71. In team modes the game shows spy planes only to the other team, so those of your own team are missing.

The boxes, lines and arrows of enemies turn yellow if you see them or they see you, that is if one of you has the other in view and nothing solid is in between, and orange if they also aim at you.

The distance at equipment and killstreaks is green for your side and red for enemies. It is white if the side is unknown, which either of Enemies and Teammates shows: in team modes without an owner and a team, like all flash, concussion, smoke and gas grenades, whoever threw them. In modes without teams these look like those of the player in slot 0.

Killstreaks have the icon that is also shown for them at the names, the marker, the helicopter and the crate of a delivery that of the Sentry Gun, SAM Turret or care package they were called for. Only the thrown marker tells which one it is: if it was too far away to be seen, or both Enemies and Teammates were off, the helicopter and the crate have the icon of the care package, and so does a helicopter that started while you watched a killcam, if the marker is gone afterwards, and with several deliveries at once the icons may be swapped.

Except for the killstreaks at the names, the visuals are client side, not limited to matches you host, and show only what the server sends, so distant equipment and killstreaks may be missing. In split screen each player gets their own.

### Stats layout
[`data/mp/stats_ddl.txt`](https://github.com/itacentury/bo1-re/blob/main/data/mp/stats_ddl.txt) in bo1-re is a dump of the MP stats DDL, the layout the stats offsets come from (bo1-re generates `include/bo1_mp/stats.h` from it). Its byte and bit offsets count from `T5_Stats_Base + 0x28`, bits from the lowest one. Arrays with an enum are indexed by the position in that enum, listed at the end of the file.
