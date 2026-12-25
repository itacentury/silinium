# Releasing

A release is a git tag `vX.Y.Z` with a GitHub release holding six files and their checksums (`SHA256SUMS`):

| File | For | Install |
|---|---|---|
| `Silinium.sprx` | CFW | `/dev_hdd0/tmp/Silinium.sprx` |
| `EBOOT.BIN` | CFW, multiplayer | `/dev_hdd0/game/<Title-ID>/USRDIR/EBOOT.BIN` |
| `EBOOT_ZM.BIN` | CFW, zombies | renamed to `EBOOT.BIN` in the game folder |
| `Silinium_hen.sprx` | PS3HEN | renamed to `/dev_hdd0/tmp/Silinium.sprx` |
| `EBOOT_HEN.BIN` | PS3HEN, multiplayer | renamed to `EBOOT.BIN` in the game folder |
| `EBOOT_ZM_HEN.BIN` | PS3HEN, zombies | renamed to `EBOOT.BIN` in the game folder |

`scripts/release.py` builds both SPRX files from the tag and collects all six files and `SHA256SUMS` in `dist/<tag>/`. Creating the tag and the GitHub release stays manual.

## Prerequisites

- The build setup from [docs/building.md](docs/building.md): `SCE_PS3_ROOT` for the PS3 SDK, and scetool with its keys for the HEN build (`SCETOOL` and `PS3`). Relative paths resolve from the repo root, as in `build.py`, but a command such as `wine scetool.exe` needs an absolute path to the .exe. If `PS3` is unset, `release.py` uses `data/` in the repo root.
- [uv](https://docs.astral.sh/uv/). It provides the Python for `release.py` and `build.py`, nothing else needs to be installed.

## Steps

1. Clean up the notes about the previous release, because the new one has those features: `git grep -nF "v1.0.0" README.md FEATURES.md` (with the version of the latest release) finds them. Remove the "newer than" marks and what is said about the old behavior, keep the new behavior as plain text, and commit that. Then make sure `main` is clean, formatted (`uv run build.py format`) and pushed, and that the build was tested on a console with CFW and with HEN.
2. Pick the version (semver; releases stay pre-releases while below `1.0.0`) and tag it locally:
   ```
   git tag -a v0.3.0 -m "Short summary"
   ```
3. Build the assets:
   ```
   uv run scripts/release.py v0.3.0
   ```
   This first downloads the EBOOTs from the previous release (see below), so a missing release fails before the build. Then it checks out the tag into a temporary worktree, so uncommitted changes never end up in a release, and runs its `build.py release hen` there, with the Python that runs `release.py`. Tags without `build.py` (v0.2.0 and older) cannot be built this way; `release.py` rejects them before downloading anything. Finally it writes `dist/v0.3.0/release-notes.md` and `dist/v0.3.0/SHA256SUMS` with the SHA-256 of the six files, and prints them.
   If the build fails or shows a problem, the tag is still local: delete it with `git tag -d v0.3.0`, fix the problem and tag again.
4. Push the tag:
   ```
   git push origin v0.3.0
   ```
5. Rewrite the Highlights in `release-notes.md`. The draft is just the commit subjects since the previous tag; the link to the feature list of the tag and the install notes below them stay as they are. Running `release.py` again keeps the edited file; `--new-notes` redrafts it.
6. On GitHub, draft a new release from the tag. Use the tag as the title, tick "Set as a pre-release" only for versions below `1.0.0` (the README links to `/releases/latest`, which skips pre-releases), paste the notes and upload the six files and `SHA256SUMS` from `dist/v0.3.0/`. Downloaded files can then be checked with `sha256sum -c SHA256SUMS`.

## EBOOTs

The EBOOTs only load `/dev_hdd0/tmp/Silinium.sprx` and do not change with the module, so every release reuses them. By default `release.py` takes them from the release of the previous tag; `--eboot-from <tag>` picks another one. It has to be v1.0.0 or newer, older releases have no zombies EBOOTs. Rebuilding v1.0.0 itself therefore needs `--eboot-from v1.0.0`.

They only need to be rebuilt if the SPRX path or the game's own EBOOT changes. The HEN one is made from the CFW one with `tools/hen_eboot.py` from [bo1-re](https://github.com/itacentury/bo1-re); the [HEN](docs/building.md#hen) section of docs/building.md describes how. The release's `EBOOT.BIN` is the CFW SPRX loader EBOOT of multiplayer (`EBOOT_MP.BIN` in the example there), and the `hen_eboot.py` output (`-o EBOOT_MP.BIN`) is uploaded renamed to `EBOOT_HEN.BIN`.

The zombies EBOOTs are both made from the CFW SPRX loader EBOOT of campaign and zombies (`EBOOT_SP_ZM.BIN`): `EBOOT_ZM.BIN` with `tools/sprx_path.py` from bo1-re, which only changes the SPRX path, and `EBOOT_ZM_HEN.BIN` with `tools/hen_eboot.py`.

Upload the new EBOOTs with that release, and later releases pick them up from there.
