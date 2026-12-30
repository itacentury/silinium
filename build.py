#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = []
# ///
"""Builds Silinium by calling the PS3 toolchain directly.

Usage: uv run build.py [debug|release|clean|format] [hen]
  hen: also sign bin/<config>/Silinium_hen.sprx for PS3HEN with scetool
debug and release also write compile_commands.json (gitignored) for clangd.

Environment:
  SCE_PS3_ROOT      PS3 SDK root (required)
  PS3_HOST_DIR      toolchain dir, default: $SCE_PS3_ROOT/host-win32 (Windows) or host-linux
                    Relative SCE_PS3_ROOT and PS3_HOST_DIR resolve from the repo root.
  PS3_EXE_SUFFIX    tool suffix, default: .exe on Windows / when using host-win32
  PS3_TOOL_WRAPPER  prefix for every SDK tool call, e.g. "wine" to run host-win32 tools on Linux
  SCETOOL           scetool command for the hen build, default: scetool (keys in $PS3, or ./data,
                    which is gitignored). Not run through PS3_TOOL_WRAPPER; include a wrapper
                    yourself, e.g. "wine scetool.exe". A path to an existing file is used as is,
                    anything else is split on whitespace. A relative path to scetool resolves from
                    the repo root, where scetool runs. Relative paths that scetool reads itself,
                    such as PS3, resolve from there too, so prefer absolute paths for them.
  CLANG_FORMAT      clang-format command for the format mode, default: clang-format. Must be
                    version 20, e.g. CLANG_FORMAT=clang-format-20 or the path to an LLVM 20 install.
                    Resolved like SCETOOL: a path to an existing file is used as is, anything else
                    is split on whitespace, and relative paths resolve from the repo root.

The format mode also runs ruff over the Python scripts through uvx, if uv is installed: ruff format,
then ruff check --fix, which also applies lint fixes. An unfixable lint error, or uvx failing to
fetch ruff (e.g. without network on the first run), ends it with exit 1 after clang-format ran.
"""

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent
NAME = "Silinium"
SRC_DIR = REPO_ROOT / "src"
# Must match clang-format-version in .github/workflows/format.yml, other versions format
# differently.
CLANG_FORMAT_VERSION = "20"
# Must match the ruff version in .github/workflows/format.yml and ruff.toml, the formatter style
# changes between versions.
RUFF_VERSION = "0.17.8"

CFLAGS = (
    # Sources in subfolders include headers from src/; the commands run from REPO_ROOT.
    "-Isrc",
    "-std=c99",
    "-ffunction-sections",
    "-fdata-sections",
    "-fno-builtin-printf",
    "-nodefaultlibs",
    "-Wno-shadow",
    "-Wno-unused-parameter",
)
# Debug is -O1: -O0 took 4 code pages (0x30AC8 bytes) and with them all 7 the module may use;
# -O1 takes 3 (0x20700 bytes). GCC 4.1 has no -Og. -g adds no pages, debug info is not loaded.
CONFIG_CFLAGS = {"debug": ("-O1", "-g", "-DSILINIUM_DEBUG"), "release": ("-O2",)}
# Release builds optimize these for size (the last -O wins), which leaves room before the text
# segment takes another page (see MAX_MODULE_PAGES). -Os can make code slower, so files with hooks
# the game calls often stay at -O2. These run once, while scripts load, on user input, for texts
# or about once per frame. The exception is utils.c: Anti-Freeze calls its sys_dbg_process_read for
# every string dvar the game formats, but there the syscall is the cost, not the code around it.
# friend_party.c hooks CG_IsPartyMember, which the game may call often, but the hook is tiny.
# So are the ones of gameplay/ that run per player and frame (disable_bomb.c, variable_zoom.c).
# The ones of sniper_wallbang.c run per bullet and per surface it hits, and only do a few checks.
# host_menu.c hooks VM_Notify, which every script notify calls, but the hook only does a few
# comparisons and calls into files that are built for size anyway.
# Don't add a helper to utils.c that is called often and does its work in its own code.
SIZE_OPTIMIZED = {
    "checksums.c",
    "cshook.c",
    "gameplay/disable_bomb.c",
    "gameplay/killcam_playercard.c",
    "gameplay/last_kill_damage.c",
    "gameplay/no_forfeit.c",
    "gameplay/players.c",
    "gameplay/precam_anims.c",
    "gameplay/sniper_wallbang.c",
    "gameplay/variable_zoom.c",
    "hooks.c",
    "host_menu/host_menu.c",
    "host_menu/host_menu_ui.c",
    "main.c",
    "notify.c",
    "party/friend_party.c",
    "party/keep_host.c",
    "party/local_name.c",
    "party/party_map.c",
    "printf.c",
    "protection/anti_god_class.c",
    "protection/client_command.c",
    "scrfct.c",
    "script_fields.c",
    "system/region_lock.c",
    "system/video_record.c",
    "system/voice_chat.c",
    "t5.c",
    "tools/performance.c",
    "tools/player_stats.c",
    "tools/stats_file.c",
    "utils.c",
}
# The linker drops what nothing references, mostly the descriptors of functions whose address is
# never taken.
LDFLAGS = ("-mprx", "-zgenprx", "-Wl,--strip-unused-data")
LDLIBS = ("-lc", "-lfs_stub", "-llv2_stub", "-lsysutil_stub")
# The module's LOAD segments take memory in 64 KB pages from the game's budget, from which
# the game also loads system modules at runtime (sysmodule loader 0x565718); one that doesn't
# fit fails with ENOMEM (0x80010004 in the log).
# Measured in MP: libvoice (0x46) and cellRec (0x35) took 128 kB each and only one fit, so
# cellRec always failed; growing the module made libvoice fail too, and the game then crashed in
# its voice code. voice_chat.c and video_record.c now skip both loads, which made room: 4 pages
# (2 text + 2 data, counted per segment as below) left 248 kB free in the main menu; 5, 6 and 7
# still booted with 184, 116 and 56 kB. A match, ZM and the store's NP commerce module (0x44)
# were not measured.
# Unconfirmed model: each segment is allocated on its own, its size rounded up to 64 KB
# (inferred from the PRX relocating its segments one by one). If the loader allocates
# text and data as one block, the per-segment sum overcounts by up to one page.
PAGE_SIZE = 0x10000
MAX_MODULE_PAGES = 7
# What the module takes now; more only warns, so a change doesn't take another page unnoticed. If
# the page is worth it, raise this. Snipers Wallbang Any Wall took the third text page in release.
EXPECTED_PAGES = {"debug": 5, "release": 5}
PT_LOAD = 1
# Same container as the HEN build of InfinityOps.sprx: retail APP SELF, key revision 4.
SCETOOL_ARGS = (
    "--sce-type=SELF",
    "--compress-data=TRUE",
    "--skip-sections=FALSE",
    "--self-add-shdrs=TRUE",
    "--key-revision=04",
    "--self-auth-id=1010000001000003",
    "--self-vendor-id=01000002",
    "--self-type=APP",
    "--self-app-version=0001000000000000",
    "--encrypt",
)


class BuildError(Exception):
    pass


def log(message: str) -> None:
    print(f"# {message}", flush=True)


def source_files(*patterns: str) -> list[Path]:
    """Files under SRC_DIR, its subfolders included, in a stable order."""
    return sorted(path for pattern in patterns for path in SRC_DIR.rglob(pattern))


def unity_parts() -> set[Path]:
    """Sources that another source #includes, compiled only through it (unity build)."""
    include = re.compile(r'^#include "([^"]+\.c)"', re.MULTILINE)
    return {
        (source.parent / name).resolve()
        for source in source_files("*.c")
        for name in include.findall(source.read_text(encoding="utf-8"))
    }


def relative(path: Path) -> str:
    """Repo-relative path, so compiler messages link to the file in the editor."""
    return path.relative_to(REPO_ROOT).as_posix()


def run(command: list[str]) -> None:
    try:
        result = subprocess.run(command, cwd=REPO_ROOT, check=False)
    except OSError as error:
        raise BuildError(f"cannot run {command[0]}: {error}") from None
    if result.returncode != 0:
        raise BuildError(f"{Path(command[0]).name} failed with exit code {result.returncode}")


def clean() -> None:
    for directory in ("bin", "objs"):
        shutil.rmtree(REPO_ROOT / directory, ignore_errors=True)
    log("cleaned bin/ and objs/")


def check_clang_format(value: str) -> list[str]:
    clang_format = tool_command(value)
    if not clang_format or not shutil.which(clang_format[0]):
        raise BuildError(f"clang-format not found ({value}), set CLANG_FORMAT")
    output = subprocess.run(
        [*clang_format, "--version"], cwd=REPO_ROOT, capture_output=True, text=True, check=False
    ).stdout
    version_line = output.splitlines()[0] if output else ""
    match = re.search(r"clang-format version (\d+)\.", version_line)
    if not match or match.group(1) != CLANG_FORMAT_VERSION:
        raise BuildError(
            f"clang-format {CLANG_FORMAT_VERSION} required (CI checks with it), found: "
            f"{version_line}\n       install it and point CLANG_FORMAT at it"
        )
    return clang_format


def format_sources() -> None:
    clang_format = check_clang_format(os.environ.get("CLANG_FORMAT") or "clang-format")
    sources = source_files("*.c", "*.h")
    run([*clang_format, "-i", *(relative(source) for source in sources)])
    log(f"formatted {relative(SRC_DIR)}/")
    if not shutil.which("uvx"):
        log("uvx not found, skipped ruff (Python scripts)")
        return
    run(["uvx", f"ruff@{RUFF_VERSION}", "format"])
    run(["uvx", f"ruff@{RUFF_VERSION}", "check", "--fix"])
    log("formatted Python scripts")


def tool_command(value: str) -> list[str]:
    """Tools run from REPO_ROOT, so relative paths resolve there, not in the current folder."""
    if (REPO_ROOT / value).is_file():
        return [str(REPO_ROOT / value)]
    command = value.split()
    if command and Path(command[0]).parent != Path():
        command[0] = str(REPO_ROOT / command[0])
    return command


def scetool_command() -> list[str]:
    value = os.environ.get("SCETOOL") or "scetool"
    command = tool_command(value)
    if not command or not shutil.which(command[0]):
        raise BuildError(f"scetool not found ({value}), set SCETOOL")
    return command


class Toolchain:
    def __init__(self) -> None:
        sdk_root = os.environ.get("SCE_PS3_ROOT")
        if not sdk_root:
            raise BuildError("SCE_PS3_ROOT is not set (path to the PS3 SDK)")
        self.sdk_root = (REPO_ROOT / sdk_root).resolve()
        is_windows = sys.platform.startswith(("win32", "cygwin", "msys"))
        default_host = "host-win32" if is_windows else "host-linux"
        # The tools run from REPO_ROOT, so a relative path must resolve there for the check too.
        host_dir = REPO_ROOT / (
            os.environ.get("PS3_HOST_DIR") or str(Path(sdk_root) / default_host)
        )
        if not host_dir.is_dir():
            raise BuildError(f"toolchain not found at {host_dir} (set PS3_HOST_DIR)")
        # An empty PS3_EXE_SUFFIX is a valid choice, only an unset one gets the default.
        suffix = os.environ.get("PS3_EXE_SUFFIX", ".exe" if "host-win32" in str(host_dir) else "")
        self.host_dir = host_dir.resolve()
        self.wrapper = os.environ.get("PS3_TOOL_WRAPPER", "").split()
        self.cc = f"{host_dir}/ppu/bin/ppu-lv2-gcc{suffix}"
        self.prx_strip = f"{host_dir}/bin/ppu-lv2-prx-strip{suffix}"
        self.make_fself = f"{host_dir}/bin/make_fself{suffix}"

    def run(self, tool: str, *args: str) -> None:
        run([*self.wrapper, tool, *args])


def write_compile_commands(sdk_root: Path, host_dir: Path) -> None:
    """compile_commands.json for clangd, which cannot read SCE_PS3_ROOT from a config file.

    clangd cannot use ppu-lv2-gcc, so the entries are a clang command for the same code:
    32-bit PowerPC like the PPU's pointers (unverified against every SDK header), without the
    host's /usr/include, with the defines ppu-lv2-gcc sets on its own. GCC's own include folder
    (ppu_intrinsics.h) comes last, so clang's builtin stddef.h and stdarg.h still win.
    """
    arguments = [
        "clang",
        "--target=powerpc-unknown-unknown",
        "-nostdlibinc",
        *CFLAGS,
        "-DSILINIUM_DEBUG",  # so clangd also checks the debug-only code
        "-D__PPU__",
        "-D__CELLOS_LV2__",
        "-isystem",
        str(sdk_root / "target" / "ppu" / "include"),
        "-isystem",
        str(sdk_root / "target" / "common" / "include"),
        *(
            argument
            for folder in sorted(host_dir.glob("ppu/lib/gcc/ppu-lv2/*/include"))
            for argument in ("-idirafter", str(folder))
        ),
    ]
    parts = unity_parts()
    # clangd parses a unity part on its own, so the static functions it uses from a sibling
    # part look undefined.
    part_arguments = ["-Wno-undefined-internal"]
    entries = [
        {
            "directory": str(REPO_ROOT),
            "file": relative(source),
            "arguments": [
                *arguments,
                *(part_arguments if source.resolve() in parts else []),
                "-c",
                relative(source),
            ],
        }
        for source in source_files("*.c")
    ]
    (REPO_ROOT / "compile_commands.json").write_text(json.dumps(entries, indent=2) + "\n")


def load_segment_sizes(elf: bytes) -> list[int]:
    """Memory sizes of the PT_LOAD segments of a big-endian ELF64.

    p_vaddr is ignored on purpose: the linker packs the segments at 0x10 alignment and
    the PRX loader relocates each one, so the link-time address says nothing about pages.
    """
    (phoff,) = struct.unpack_from(">Q", elf, 0x20)
    phentsize, phnum = struct.unpack_from(">HH", elf, 0x36)
    sizes = []
    for i in range(phnum):
        header = phoff + i * phentsize
        (p_type,) = struct.unpack_from(">I", elf, header)
        if p_type == PT_LOAD:
            sizes.append(struct.unpack_from(">Q", elf, header + 0x28)[0])
    return sizes


def check_pages(prx: str, config: str) -> None:
    sizes = load_segment_sizes((REPO_ROOT / prx).read_bytes())
    pages = [-(-size // PAGE_SIZE) for size in sizes]
    for i, (size, count) in enumerate(zip(sizes, pages, strict=True)):
        log(f"segment {i}: 0x{size:X} bytes, {count} pages of 64 KB")
    # Logged to tell the two models apart on a build where they differ.
    log(f"{sum(pages)} pages per segment, {-(-sum(sizes) // PAGE_SIZE)} as one block")
    if sum(pages) > MAX_MODULE_PAGES:
        raise BuildError(
            f"the module takes {sum(pages)} pages of 64 KB, at most {MAX_MODULE_PAGES} fit: "
            "the game's runtime module loads may fail with ENOMEM, shrink static buffers "
            "(the per-segment page model is unconfirmed, see PAGE_SIZE in build.py)"
        )
    if sum(pages) > EXPECTED_PAGES[config]:
        print(
            f"warning: the {config} module takes {sum(pages)} pages of 64 KB instead of "
            f"{EXPECTED_PAGES[config]}, see EXPECTED_PAGES in build.py",
            file=sys.stderr,
            flush=True,
        )


def build(config: str, hen: bool) -> None:
    # Check scetool before compiling, so a missing one fails fast.
    scetool = scetool_command() if hen else []
    parts = unity_parts()
    sources = [source for source in source_files("*.c") if source.resolve() not in parts]
    # A moved or renamed file would silently go back to -O2.
    compiled = {source.relative_to(SRC_DIR).as_posix() for source in sources}
    if unknown := SIZE_OPTIMIZED - compiled:
        raise BuildError(f"SIZE_OPTIMIZED lists files that are not compiled: {sorted(unknown)}")
    toolchain = Toolchain()
    write_compile_commands(toolchain.sdk_root, toolchain.host_dir)
    obj_dir = REPO_ROOT / "objs" / config
    out_dir = REPO_ROOT / "bin" / config
    obj_dir.mkdir(parents=True, exist_ok=True)
    out_dir.mkdir(parents=True, exist_ok=True)

    objects = []
    for source in sources:
        # Mirrors the folders of src/, so equal names in different folders don't collide.
        obj_path = obj_dir / source.relative_to(SRC_DIR).with_suffix(".o")
        obj_path.parent.mkdir(parents=True, exist_ok=True)
        obj = relative(obj_path)
        flags = [*CFLAGS, *CONFIG_CFLAGS[config]]
        if config == "release" and source.relative_to(SRC_DIR).as_posix() in SIZE_OPTIMIZED:
            flags.append("-Os")
        log(f"compiling {relative(source)}")
        toolchain.run(toolchain.cc, *flags, "-c", relative(source), "-o", obj)
        objects.append(obj)

    prx = relative(out_dir / f"{NAME}.prx")
    sprx = relative(out_dir / f"{NAME}.sprx")
    log(f"linking {prx}")
    toolchain.run(toolchain.cc, *LDFLAGS, *objects, *LDLIBS, "-o", prx)
    check_pages(prx, config)
    if config == "release":
        log(f"stripping {prx}")
        toolchain.run(toolchain.prx_strip, prx, "-o", prx)
    log(f"signing {sprx}")
    # Compressed, the file is less than half as large. The loader unpacks it, so the memory the
    # module takes stays the same.
    compress = ["-c"] if config == "release" else []
    toolchain.run(toolchain.make_fself, *compress, prx, sprx)
    log(f"done: {sprx}")

    if hen:
        sign_hen(scetool, prx, out_dir / f"{NAME}_hen.sprx")


def sign_hen(scetool: list[str], prx: str, hen_sprx: Path) -> None:
    log(f"signing {relative(hen_sprx)}")
    hen_sprx.unlink(missing_ok=True)
    run([*scetool, *SCETOOL_ARGS, prx, relative(hen_sprx)])
    # scetool can exit 0 without writing anything, e.g. when its keys are missing.
    if not hen_sprx.is_file():
        raise BuildError(f"scetool did not write {relative(hen_sprx)} (keys missing?)")
    log(f"done: {relative(hen_sprx)}")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Builds Silinium with the PS3 toolchain.",
        epilog="See the module docstring of build.py for the environment variables.",
    )
    parser.add_argument(
        "config", nargs="?", default="debug", choices=("debug", "release", "clean", "format")
    )
    parser.add_argument("target", nargs="?", choices=("hen",))
    args = parser.parse_args()
    if args.target and args.config in ("clean", "format"):
        parser.error(f"{args.target} only applies to debug and release")
    return args


def main() -> int:
    args = parse_args()
    try:
        if args.config == "clean":
            clean()
        elif args.config == "format":
            format_sources()
        else:
            build(args.config, args.target == "hen")
    except BuildError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
