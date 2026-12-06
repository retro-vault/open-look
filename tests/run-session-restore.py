#!/usr/bin/env python3
"""Save a real Clock layout and restore it in a new isolated Xephyr session.

Run: python3 tests/run-session-restore.py --build build/docker
Requires Xvfb, Xephyr, xdotool, xprop, xwininfo, a C compiler and Xlib headers.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time


def run(command, env):
    return subprocess.run([str(arg) for arg in command], env=env, check=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          text=True, timeout=15).stdout


def wait_for(predicate):
    for _ in range(150):
        if predicate():
            return
        time.sleep(0.05)
    raise AssertionError("Timed out waiting for session restoration")


def stop(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build/docker"))
    args = parser.parse_args()
    runtime = args.build.resolve() / "runtime"
    processes = []
    with tempfile.TemporaryDirectory(prefix="openlook-restore-") as temporary:
        directory = Path(temporary)
        home = directory / "home with spaces"
        home.mkdir()
        layout = home / ".xtoolplaces"
        restored = home / "restored"
        (home / ".Xdefaults").write_text(
            "OpenWindows.KeyboardCommands: Full\nOpenWindows.ServerGrabs: False\n")
        menu = home / "menu"
        menu.write_text('"Workspace" TITLE\n"Restart WM" DEFAULT RESTART\n')
        env = dict(os.environ, HOME=str(home), OPENWINHOME=str(runtime),
                   OPENLOOK_CONFIG_DIR=str(runtime / "etc/openlook"),
                   PATH=str(runtime / "bin") + ":" + os.environ["PATH"],
                   LD_LIBRARY_PATH=str(runtime / "lib"), LANG="C", LC_ALL="C",
                   OLWMMENU=str(menu), XENVIRONMENT=str(home / ".Xdefaults"))
        env.pop("DISPLAY", None)

        def server(command, environment):
            number = directory / f"display-{len(processes)}"
            with number.open("w") as descriptor:
                process = subprocess.Popen(
                    command + ["-displayfd", str(descriptor.fileno())],
                    env=environment, pass_fds=(descriptor.fileno(),),
                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            processes.append(process)
            wait_for(lambda: number.read_text().strip())
            assert process.poll() is None
            return process, ":" + number.read_text().strip()

        def clocks():
            result = subprocess.run(["xdotool", "search", "--class", "^clock$"],
                                    env=env, text=True, stdout=subprocess.PIPE,
                                    stderr=subprocess.PIPE, timeout=5)
            assert result.returncode in (0, 1), result.stderr
            return result.stdout.splitlines()

        def geometry(window):
            info = run(["xwininfo", "-id", window], env)
            return tuple(int(re.search(pattern, info)[1]) for pattern in (
                r"Absolute upper-left X:\s+(-?\d+)",
                r"Absolute upper-left Y:\s+(-?\d+)",
                r"Width:\s+(\d+)", r"Height:\s+(\d+)"))

        def restart_wm(wm):
            def slave_pids():
                children = Path(f"/proc/{wm.pid}/task/{wm.pid}/children").read_text()
                found = set()
                for child in children.split():
                    try:
                        if Path(f"/proc/{child}/comm").read_text().strip() == "olwmslave":
                            found.add(child)
                    except FileNotFoundError:
                        pass
                return found

            wait_for(slave_pids)
            before = slave_pids()
            run(["xdotool", "mousemove", "20", "20", "click", "3"], env)
            time.sleep(0.15)
            run(["xdotool", "key", "Return"], env)
            # A new slave PID proves the menu actually re-executed the WM.
            wait_for(lambda: slave_pids() - before)
            time.sleep(0.15)
            assert wm.poll() is None

        try:
            close = directory / "close-window"
            run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                 Path(__file__).with_name("mosaix-window-close.c"),
                 "-lX11", "-o", close], env)
            _, parent = server(["Xvfb", "-screen", "0", "1100x800x24",
                                "-noreset", "-nolisten", "tcp"], env)
            fonts = ",".join(str(runtime / "share/fonts/openlook/bdf" / leaf)
                             for leaf in ("misc", "75dpi", "100dpi")) + ",built-ins"

            def session():
                nested, display = server(
                    ["Xephyr", "-screen", "1000x700", "-noreset", "-ac",
                     "-nolisten", "tcp", "-fp", fonts], dict(env, DISPLAY=parent))
                env["DISPLAY"] = display
                log = directory / f"wm-{len(processes)}.log"
                with log.open("w") as output:
                    wm = subprocess.Popen([str(runtime / "bin/olwm")], env=env,
                                          stdout=output, stderr=output)
                processes.append(wm)
                wait_for(lambda: "= 1" in run(
                    ["xprop", "-root", "_OPENLOOK_LAYOUT_RESTORED"], env))
                assert wm.poll() is None, log.read_text()
                return nested, wm, log

            nested, wm, _ = session()
            assert not layout.exists() and not clocks()
            clock = subprocess.Popen([str(runtime / "bin/clock"), "-Wp", "120",
                                      "180", "-Ws", "220", "170"], env=env,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            processes.append(clock)
            wait_for(lambda: len(clocks()) == 1)
            window = clocks()[0]
            before = geometry(window)
            run([runtime / "bin/xtoolplaces", "-f", layout], env)
            assert "clock" in layout.read_text(), layout.read_text()
            with layout.open("a") as output:
                output.write('printf x >> "$HOME/restored"\n')
            layout.chmod(0o600)  # Saved scripts do not need executable permission.
            restart_wm(wm)
            assert clocks() == [window] and not restored.exists()
            run([close, window], env)
            assert clock.wait(timeout=5) == 0
            stop(wm)  # Keep the X server alive until WM cleanup has completed.
            stop(nested)

            nested, wm, _ = session()
            wait_for(lambda: len(clocks()) == 1 and restored.exists())
            window = clocks()[0]
            assert geometry(window) == before, (geometry(window), before)
            assert restored.read_text() == "x"
            restart_wm(wm)
            assert clocks() == [window] and restored.read_text() == "x"
            run([close, window], env)
            wait_for(lambda: not clocks())
            stop(wm)
            stop(nested)

            layout.write_text("exit 7\n")
            nested, wm, _ = session()
            restart_wm(wm)
            assert not clocks() and wm.poll() is None
            stop(wm)
            stop(nested)

            layout.unlink()
            os.mkfifo(layout)
            nested, wm, log = session()
            wait_for(lambda: "not a regular file" in log.read_text())
            assert wm.poll() is None
            print("Layout restore: real save, new-session geometry, no duplicates "
                  "on Restart WM, missing/failed/non-regular scripts passed.")
        finally:
            for process in reversed(processes):
                stop(process)


if __name__ == "__main__":
    main()
