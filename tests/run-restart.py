#!/usr/bin/env python3
"""Test REBOOT in isolated Xephyr using only a fake systemctl.

Run: python3 tests/run-restart.py --build build/docker
Requires Xvfb, Xephyr, xdotool, xprop and ImageMagick.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time


def run(command, env):
    return subprocess.run(command, env=env, check=True, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          timeout=10).stdout


def wait_for(predicate):
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if predicate():
            return
        time.sleep(0.05)
    raise AssertionError("Timed out waiting for desktop response")


def server(command, env, processes, directory):
    display = directory / f"display-{len(processes)}"
    with display.open("w") as descriptor:
        process = subprocess.Popen(
            command + ["-displayfd", str(descriptor.fileno())], env=env,
            pass_fds=(descriptor.fileno(),), stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL)
    processes.append(process)
    wait_for(lambda: display.read_text().strip())
    assert process.poll() is None
    return ":" + display.read_text().strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build/docker"))
    args = parser.parse_args()
    runtime = args.build.resolve() / "runtime"
    artifacts = args.build.resolve() / "restart-test"
    artifacts.mkdir(exist_ok=True)
    processes = []
    with tempfile.TemporaryDirectory(prefix="openlook-restart-") as temporary:
        directory = Path(temporary)
        fake_bin = directory / "bin"
        fake_bin.mkdir()
        calls = directory / "calls"
        outcome = directory / "outcome"
        outcome.write_text("0")
        fake = fake_bin / "systemctl"
        fake.write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$REBOOT_TEST_CALLS"\n'
                        'read status < "$REBOOT_TEST_OUTCOME"\nexit "$status"\n')
        fake.chmod(0o700)
        menu = directory / "menu"
        menu.write_text('"Workspace" TITLE\n"Restart..." DEFAULT REBOOT\n')
        (directory / ".Xdefaults").write_text(
            "OpenWindows.KeyboardCommands: Full\nOpenWindows.ServerGrabs: False\n")
        env = dict(os.environ, HOME=str(directory), OPENWINHOME=str(runtime),
                   OPENLOOK_CONFIG_DIR=str(runtime / "etc/openlook"),
                   LD_LIBRARY_PATH=str(runtime / "lib"), LANG="C", LC_ALL="C",
                   OLWMMENU=str(menu), XENVIRONMENT=str(directory / ".Xdefaults"),
                   REBOOT_TEST_CALLS=str(calls), REBOOT_TEST_OUTCOME=str(outcome))
        env.pop("DISPLAY", None)
        try:
            parent = server(["Xvfb", "-screen", "0", "1100x800x24", "-noreset",
                             "-nolisten", "tcp"], env, processes, directory)
            fonts = ",".join(str(runtime / "share/fonts/openlook/bdf" / leaf)
                             for leaf in ("misc", "75dpi", "100dpi")) + ",built-ins"
            env["DISPLAY"] = server(
                ["Xephyr", "-screen", "1000x700", "-noreset", "-ac", "-nolisten",
                 "tcp", "-fp", fonts], dict(env, DISPLAY=parent), processes, directory)
            # The WM's PATH contains ONLY our fake command, never real systemctl.
            with (artifacts / "olwm.log").open("w") as log:
                wm = subprocess.Popen([str(runtime / "bin/olwm")],
                                      env=dict(env, PATH=str(fake_bin)),
                                      stdout=log, stderr=log)
            processes.append(wm)
            wait_for(lambda: "_SUN_OL_WIN_ATTR_5" in
                     run(["xprop", "-root", "_SUN_WM_PROTOCOLS"], env))

            def key(*keys):
                run(["xdotool", "key", "--clearmodifiers", *keys], env)
                time.sleep(0.15)

            def prompt():
                run(["xdotool", "mousemove", "100", "100", "click", "3"], env)
                time.sleep(0.15)
                key("Return")

            def screenshot(name):
                run(["import", "-window", "root", str(artifacts / name)], env)

            prompt()
            screenshot("confirmation.png")
            key("Return")  # Cancel is the default.
            assert not calls.exists(), "Default action must not request a reboot"
            prompt()
            key("Escape")
            assert not calls.exists(), "Escape must not request a reboot"
            prompt()
            key("Left", "space")
            wait_for(calls.exists)
            assert calls.read_text() == "--no-ask-password --no-block reboot\n"
            assert wm.poll() is None, "WM must leave shutdown to the system"

            outcome.write_text("1")
            prompt()
            key("Left", "space")
            wait_for(lambda: len(calls.read_text().splitlines()) == 2)
            screenshot("failure.png")
            key("Return")  # Dismiss failure notice.
            assert wm.poll() is None, "Failed reboot must keep the desktop running"

            # Missing systemctl must also report failure and preserve the session.
            fake.unlink()
            prompt()
            key("Left", "space")
            screenshot("missing-command.png")
            key("Return")
            prompt()
            key("Return")
            assert len(calls.read_text().splitlines()) == 2
            assert wm.poll() is None
            print("Restart: default Cancel, Escape, confirmed request, rejection, "
                  "and missing command passed (fake systemctl only).")
        finally:
            for process in reversed(processes):
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=5)


if __name__ == "__main__":
    main()
