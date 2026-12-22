#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = []
# ///
"""Deploys Silinium to a PS3, starts Black Ops and reads the console log.

Needs webMAN MOD on the console (HTTP and FTP; 1.47.36 refuses /xmb.ps3$exit in a game,
the latest version exits fine) and, for the log, the ProDG Target Manager with the console
added as a target (ps3ctrl). The console is picked by PS3_HOST, its
Target Manager entry by the same host.

Environment:
  PS3_HOST    IP or host name of the console (required)
  PS3_GAME    game folder for webMAN's /play.ps3, e.g. /dev_hdd0/GAMES/BLES01033-[...]
              (default: the first Black Ops folder in /dev_hdd0/GAMES)

Usage: uv run scripts/console.py {deploy,quit,start,pad,log,run} ...
  run --until "Host menu: display"   quit, deploy, start and log until the text or timeout
"""

import argparse
import ftplib
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SPRX_TARGET = "/dev_hdd0/tmp/Silinium.sprx"
GAMES_DIR = "/dev_hdd0/GAMES"
GAME_PATTERN = re.compile(r"^(BLES|BLUS)\d{5}-\[.*Black.Ops\]$")
HTTP_TIMEOUT = 15
# Seconds the game may take to leave to the XMB, the XMB needs before it starts a game again,
# and the log needs to register before the game starts.
QUIT_TIMEOUT = 30
XMB_SETTLE_WAIT = 5
LOG_REGISTER_WAIT = 3


class ConsoleError(Exception):
    pass


def host() -> str:
    value = os.environ.get("PS3_HOST")
    if not value:
        raise ConsoleError("set PS3_HOST to the console's IP")
    return value


def webman(path: str) -> str:
    url = f"http://{host()}{urllib.parse.quote(path, safe='/?&=$;:[]')}"
    try:
        with urllib.request.urlopen(url, timeout=HTTP_TIMEOUT) as response:
            return response.read().decode("utf-8", errors="replace")
    except (urllib.error.URLError, TimeoutError, ConnectionError) as error:
        raise ConsoleError(f"webMAN on {host()} not reachable ({error})") from error


def ps3ctrl() -> str:
    found = shutil.which("ps3ctrl")
    if found:
        return found
    sn_path = os.environ.get("SN_PS3_PATH")
    if sn_path and (Path(sn_path) / "bin" / "ps3ctrl.exe").exists():
        return str(Path(sn_path) / "bin" / "ps3ctrl.exe")
    raise ConsoleError("ps3ctrl not found, install the ProDG Target Manager")


def target() -> str:
    """The Target Manager name of the target whose host is PS3_HOST."""
    result = subprocess.run(
        [ps3ctrl(), "-nc", "list"], capture_output=True, text=True, errors="replace"
    )
    for block in target_blocks(result.stdout):
        # Host carries the port, e.g. 192.168.0.10:1000.
        if block.get("Host", "").rsplit(":", 1)[0] == host() and block.get("Name"):
            return block["Name"]
    raise ConsoleError(f"no Target Manager target with host {host()}")


def target_blocks(listing: str) -> list[dict[str, str]]:
    """The fields of each target in `ps3ctrl -nc list`, whose blocks start with a "-" line."""
    blocks: list[dict[str, str]] = []
    for line in listing.splitlines():
        line = line.strip()
        if line == "-":
            blocks.append({})
        elif ":" in line and blocks:
            key, value = line.split(":", 1)
            blocks[-1][key.strip()] = value.strip()
    return blocks


def running_pid() -> str | None:
    """The pid of the running game from webMAN's status page, None in the XMB."""
    match = re.search(r"pid=([0-9a-fA-F]{8})", webman("/cpursx.ps3"))
    return match.group(1) if match else None


def quit_game() -> None:
    pid = running_pid()
    if not pid:
        print("No game running.")
        return
    print(f"Exiting process 0x{pid} to the XMB.")
    # webMAN's own exit. Terminating the process through the Target Manager instead left a
    # black screen and a hung webMAN until the console was restarted.
    webman("/xmb.ps3$exit")
    deadline = time.monotonic() + QUIT_TIMEOUT
    while running_pid() == pid:
        if time.monotonic() >= deadline:
            raise ConsoleError("exit to XMB failed, quit the game on the console")
        time.sleep(1)
    time.sleep(XMB_SETTLE_WAIT)


def deploy(config: str, hen: bool) -> None:
    name = "Silinium_hen.sprx" if hen else "Silinium.sprx"
    sprx = REPO_ROOT / "bin" / config / name
    if not sprx.exists():
        raise ConsoleError(f"{sprx} missing, build it first (uv run build.py {config})")
    try:
        with ftplib.FTP(host(), timeout=HTTP_TIMEOUT) as ftp:
            ftp.login()
            with sprx.open("rb") as file:
                ftp.storbinary(f"STOR {SPRX_TARGET}", file)
    except (ftplib.Error, OSError) as error:
        raise ConsoleError(f"FTP upload to {host()} failed ({error})") from error
    print(f"Uploaded {sprx.relative_to(REPO_ROOT)} to {SPRX_TARGET}.")


def game_path() -> str:
    configured = os.environ.get("PS3_GAME")
    if configured:
        return configured
    # The last segment, so links by full path and relative ones both match.
    hrefs = re.findall(r'href="([^"]+)"', webman(GAMES_DIR))
    for href in hrefs:
        decoded = urllib.parse.unquote_plus(href.rstrip("/").rsplit("/", 1)[-1])
        if GAME_PATTERN.match(decoded):
            return f"{GAMES_DIR}/{decoded}"
    raise ConsoleError(f"no Black Ops folder in {GAMES_DIR}, set PS3_GAME")


def start_game() -> None:
    path = game_path()
    webman(f"/play.ps3{path}")
    print(f"Started {path}; pick multiplayer or zombies on the console if asked.")


def press(button: str) -> None:
    webman(f"/pad.ps3?{button}")


class LogStream:
    """The ps3ctrl console process and the thread that prints its output."""

    def __init__(self, process: subprocess.Popen, thread: threading.Thread) -> None:
        self.process = process
        self.thread = thread

    def join(self) -> None:
        self.thread.join()

    def stop(self) -> None:
        self.process.terminate()
        self.thread.join()


def start_log(seconds: int, until: str | None, out: Path | None) -> LogStream:
    command = [ps3ctrl(), "-t", target(), "console", "-p", "ALL", "-y", str(seconds)]
    if until:
        command += ["-e", until]
    process = subprocess.Popen(
        command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace"
    )

    def pump() -> None:
        with (out or Path(os.devnull)).open("w", encoding="utf-8") as file:
            for line in process.stdout:
                sys.stdout.write(line)
                sys.stdout.flush()
                file.write(line)
        process.wait()

    # Daemon, so a pump left running can't keep the interpreter alive.
    thread = threading.Thread(target=pump, daemon=True)
    thread.start()
    return LogStream(process, thread)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)

    deploy_parser = commands.add_parser("deploy", help="upload the SPRX")
    run_parser = commands.add_parser("run", help="quit, deploy, start and read the log")
    for sub in (deploy_parser, run_parser):
        sub.add_argument("--config", choices=("release", "debug"), default="release")
        sub.add_argument("--hen", action="store_true", help="upload Silinium_hen.sprx")

    commands.add_parser("quit", help="terminate the running game")
    commands.add_parser("start", help="start Black Ops through webMAN")
    pad_parser = commands.add_parser("pad", help="press a pad button through webMAN")
    pad_parser.add_argument("button", help="e.g. cross, circle, up, down")

    log_parser = commands.add_parser("log", help="print the console output")
    for sub in (log_parser, run_parser):
        sub.add_argument("--seconds", type=int, default=120, help="stop after (default 120)")
        sub.add_argument("--until", help="stop when this text appears")
        sub.add_argument("--out", type=Path, help="also write the log to this file")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    try:
        if args.command == "deploy":
            deploy(args.config, args.hen)
        elif args.command == "quit":
            quit_game()
        elif args.command == "start":
            start_game()
        elif args.command == "pad":
            press(args.button)
        elif args.command == "log":
            start_log(args.seconds, args.until, args.out).join()
        elif args.command == "run":
            quit_game()
            deploy(args.config, args.hen)
            log = start_log(args.seconds, args.until, args.out)
            try:
                time.sleep(LOG_REGISTER_WAIT)
                start_game()
            except BaseException:
                log.stop()
                raise
            log.join()
    except ConsoleError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
