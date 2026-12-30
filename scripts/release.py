#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = []
# ///
"""Builds the release assets of a tag into dist/<tag>/.

Builds Silinium.sprx and Silinium_hen.sprx from the tag in a clean worktree (build.py release
hen), downloads the EBOOTs (EBOOT_FILES) from an earlier GitHub release (they do not change
between releases), drafts the release notes and writes SHA256SUMS. See RELEASING.md.

Usage: uv run scripts/release.py <tag> [--eboot-from <tag>] [--new-notes]
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DIST_DIR = REPO_ROOT / "dist"
SPRX_FILES = ("Silinium.sprx", "Silinium_hen.sprx")
EBOOT_FILES = ("EBOOT.BIN", "EBOOT_HEN.BIN", "EBOOT_ZM.BIN", "EBOOT_ZM_HEN.BIN")
CHECKSUMS_FILE = "SHA256SUMS"
DEFAULT_GITHUB_REPO = "itacentury/silinium"
RELEASE_TAG_PATTERN = re.compile(r"v\d+\.\d+\.\d+")
DOWNLOAD_TIMEOUT = 60  # seconds without data before a download fails
# Environment variables of build.py that hold a path.
PATH_VARIABLES = ("SCE_PS3_ROOT", "PS3_HOST_DIR", "PS3")

INSTALL_NOTES = """## Notes

Back up the original `EBOOT.BIN` first. Multiplayer and zombies need different EBOOTs that are \
both installed as `EBOOT.BIN`, so only one of them can be installed at a time. The \
`.sprx` is the same for both.

### CFW

- Put `Silinium.sprx` in `/dev_hdd0/tmp/`
- Multiplayer: put `EBOOT.BIN` in `/dev_hdd0/game/<Title-ID>/USRDIR/`
- Zombies: rename `EBOOT_ZM.BIN` to `EBOOT.BIN` and put it in the same folder

### HEN

- Rename `Silinium_hen.sprx` to `Silinium.sprx` and put it in `/dev_hdd0/tmp/`
- Multiplayer: rename `EBOOT_HEN.BIN` to `EBOOT.BIN` and put it in \
`/dev_hdd0/game/<Title-ID>/USRDIR/`
- Zombies: rename `EBOOT_ZM_HEN.BIN` to `EBOOT.BIN` and put it in the same folder

### Mods

- Mods go in `/dev_hdd0/tmp/Silinium/{mp,zm}/<mod>` (lowercase names)
- Zombies has Anti-Freeze and a host menu with fewer options, the other multiplayer \
features are not available there
- The zombies EBOOT also runs the campaign, so a `zm` mod also replaces the scripts the \
campaign loads from the same path
"""


class ReleaseError(Exception):
    pass


def log(message: str) -> None:
    print(f"# {message}", flush=True)


def git(*args: str) -> str:
    # git writes commit subjects as UTF-8, the locale encoding (cp1252 on Windows) garbles them.
    try:
        result = subprocess.run(
            ["git", *args],
            cwd=REPO_ROOT,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            check=False,
        )
    except OSError as error:
        raise ReleaseError(f"cannot run git: {error}") from None
    if result.returncode != 0:
        raise ReleaseError(f"git {' '.join(args)} failed: {result.stderr.strip()}")
    return result.stdout.strip()


def require_tag(tag: str) -> None:
    if not RELEASE_TAG_PATTERN.fullmatch(tag):
        raise ReleaseError(f"{tag} is not a release tag, expected vX.Y.Z (e.g. v0.3.0)")
    try:
        git("rev-parse", "-q", "--verify", f"refs/tags/{tag}")
    except ReleaseError:
        raise ReleaseError(f"tag {tag} does not exist, create it first") from None


def require_build_script(tag: str) -> None:
    try:
        git("cat-file", "-e", f"{tag}:build.py")
    except ReleaseError:
        raise ReleaseError(f"{tag} has no build.py, v0.2.0 and older cannot be built") from None


def previous_tag(tag: str) -> str | None:
    """The newest release tag (vX.Y.Z) before tag, None for the first release."""
    try:
        # --match skips other tags, e.g. local test tags, which have no release to take EBOOTs from.
        return git("describe", "--tags", "--abbrev=0", "--match", "v[0-9]*", f"{tag}^")
    except ReleaseError:
        return None


def github_repo() -> str:
    """owner/name of the origin remote, for ssh and https URLs."""
    try:
        url = git("remote", "get-url", "origin")
    except ReleaseError:
        return DEFAULT_GITHUB_REPO
    match = re.search(r"github\.com[:/]([^/]+/[^/]+?)(?:\.git)?/?$", url)
    return match.group(1) if match else DEFAULT_GITHUB_REPO


def build_environment() -> dict[str, str]:
    environment = dict(os.environ)
    # build.py resolves relative paths from its own folder, the worktree, which lacks untracked
    # files such as a local scetool. Resolve them from this repo, as a build here would.
    for name in PATH_VARIABLES:
        value = environment.get(name)
        if value and not Path(value).is_absolute():
            environment[name] = str(REPO_ROOT / value)
    # SCETOOL can also be a command such as "wine scetool.exe", only a path to a file is resolved.
    scetool = environment.get("SCETOOL")
    if scetool and (REPO_ROOT / scetool).is_file():
        environment["SCETOOL"] = str(REPO_ROOT / scetool)
    # The worktree has no data/ (scetool's default key folder), point scetool at the repo's.
    key_dir = REPO_ROOT / "data"
    if "PS3" not in environment and key_dir.is_dir():
        environment["PS3"] = str(key_dir)
    return environment


def remove_worktree(worktree: Path) -> None:
    try:
        git("worktree", "remove", "--force", str(worktree))
    except ReleaseError as error:
        log(f"warning: {error}; clean up later with git worktree prune")


def build_sprx(tag: str, output_dir: Path) -> None:
    # Cleanup is best effort: on Windows an antivirus can still hold a file, and a failed cleanup
    # must neither hide a build error nor fail a successful build.
    with tempfile.TemporaryDirectory(
        prefix="silinium-release-", ignore_cleanup_errors=True
    ) as temp_dir:
        worktree = Path(temp_dir) / "worktree"
        log(f"checking out {tag} into {worktree}")
        git("worktree", "add", "--detach", str(worktree), tag)
        try:
            log(f"building {tag}")
            result = subprocess.run(
                [sys.executable, "build.py", "release", "hen"],
                cwd=worktree,
                env=build_environment(),
                check=False,
            )
            if result.returncode != 0:
                raise ReleaseError(f"build.py failed with exit code {result.returncode}")
            for name in SPRX_FILES:
                shutil.copy2(worktree / "bin" / "release" / name, output_dir / name)
        finally:
            remove_worktree(worktree)


def download_eboots(eboot_tag: str, output_dir: Path) -> None:
    repo = github_repo()
    for name in EBOOT_FILES:
        url = f"https://github.com/{repo}/releases/download/{eboot_tag}/{name}"
        log(f"downloading {url}")
        try:
            with (
                urllib.request.urlopen(url, timeout=DOWNLOAD_TIMEOUT) as response,
                (output_dir / name).open("wb") as file,
            ):
                shutil.copyfileobj(response, file)
        # OSError also covers URLError and errors while reading (timeout, connection reset).
        except OSError as error:
            raise ReleaseError(f"download of {url} failed: {error}") from None


def write_release_notes(tag: str, previous: str | None, output_dir: Path, redraft: bool) -> Path:
    path = output_dir / "release-notes.md"
    # The notes are rewritten by hand after the first run, a re-run must not lose that.
    if path.exists() and not redraft:
        log("kept existing release notes (pass --new-notes to redraft)")
        return path
    commit_range = f"{previous}..{tag}" if previous else tag
    subjects = git("log", "--format=- %s", commit_range)
    # FEATURES.md on main is ahead of the release, the tag keeps the version that matches it.
    features_url = f"https://github.com/{github_repo()}/blob/{tag}/FEATURES.md"
    notes = (
        "## Highlights\n\n"
        "<!-- Draft from the commit subjects, rewrite as user-facing highlights. -->\n"
        f"{subjects}\n\n"
        f"All features of this version: [FEATURES.md]({features_url})\n\n"
        f"{INSTALL_NOTES}"
    )
    path.write_text(notes, encoding="utf-8", newline="\n")
    return path


def sha256(path: Path) -> str:
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def write_checksums(output_dir: Path) -> Path:
    """Writes SHA256SUMS in sha256sum's format, so a download can be checked with sha256sum -c."""
    lines = (f"{sha256(output_dir / name)}  {name}\n" for name in (*SPRX_FILES, *EBOOT_FILES))
    path = output_dir / CHECKSUMS_FILE
    path.write_text("".join(lines), encoding="utf-8", newline="\n")
    return path


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Builds the release assets of a tag.")
    parser.add_argument("tag", help="existing release tag, e.g. v0.3.0")
    parser.add_argument(
        "--eboot-from",
        metavar="TAG",
        help="release to take the EBOOTs from (default: the previous tag)",
    )
    parser.add_argument(
        "--new-notes",
        action="store_true",
        help="redraft release-notes.md even if it exists (it is kept by default)",
    )
    return parser.parse_args()


def release(tag: str, eboot_from: str | None, new_notes: bool) -> None:
    # The checks below treat any git error as their own failure, a missing git would read as a
    # missing tag.
    if not shutil.which("git"):
        raise ReleaseError("git not found, install it or add it to PATH")
    require_tag(tag)
    require_build_script(tag)
    previous = previous_tag(tag)
    eboot_tag = eboot_from or previous
    if not eboot_tag:
        raise ReleaseError(f"no tag before {tag} to take the EBOOTs from, pass --eboot-from")

    output_dir = DIST_DIR / tag
    output_dir.mkdir(parents=True, exist_ok=True)

    # The download is quick, fail on a missing EBOOT release before the long build.
    download_eboots(eboot_tag, output_dir)
    build_sprx(tag, output_dir)
    notes = write_release_notes(tag, previous, output_dir, new_notes)

    checksums = write_checksums(output_dir)
    log(f"assets in {output_dir}:")
    print(checksums.read_text(encoding="utf-8"), end="")
    log(f"release notes draft: {notes}")
    file_count = len((*SPRX_FILES, *EBOOT_FILES, CHECKSUMS_FILE))
    log(f"next: edit the notes, create the {tag} release on GitHub, upload the {file_count} files")


def main() -> int:
    arguments = parse_arguments()
    try:
        release(arguments.tag, arguments.eboot_from, arguments.new_notes)
    except ReleaseError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
