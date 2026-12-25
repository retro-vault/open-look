#!/usr/bin/env python3
"""Test UTF-8 and legacy panels, XIM/Compose and keyboard input in Xephyr."""
import argparse
import os
from pathlib import Path
import select
import subprocess
import tempfile
import time


def start_server(command, env, processes, directory):
    number = directory / f"display-{len(processes)}"
    log = directory / f"server-{len(processes)}.log"
    with number.open("w+") as descriptor, log.open("w") as output:
        process = subprocess.Popen(
            command + ["-displayfd", str(descriptor.fileno())], env=env,
            pass_fds=(descriptor.fileno(),), stdout=output, stderr=output)
    processes.append(process)
    for _ in range(100):
        if number.read_text().strip():
            return ":" + number.read_text().strip()
        if process.poll() is not None:
            raise AssertionError(log.read_text())
        time.sleep(0.05)
    raise AssertionError("X server did not start")


def line(client):
    # Pipes are unbuffered; select must see every pending response.
    data = bytearray()
    while not data.endswith(b"\n"):
        assert select.select([client.stdout], [], [], 15)[0], "Client timed out"
        chunk = client.stdout.read(1)
        assert chunk, f"Client exited: {client.poll()}"
        data += chunk
    return data.decode().rstrip("\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--debug", action="store_true")
    args = parser.parse_args()
    build = args.build.resolve()
    runtime = build / "runtime"
    processes = []
    with tempfile.TemporaryDirectory(prefix="openlook-utf8-") as temporary:
        directory = Path(temporary)
        env = dict(os.environ, HOME=str(directory), OPENWINHOME=str(runtime),
                   LD_LIBRARY_PATH=str(runtime / "lib"), LANG="C", LC_ALL="C",
                   OPENLOOK_UTF8="1", XMODIFIERS="@im=none",
                   XV_USE_XGETVISUALINFO_ALL="1")
        (directory / ".XCompose").write_text(
            'include "%L"\n<Multi_key> <z> <z> : "' + "ž" * 80 + '"\n')
        try:
            host = start_server(["Xvfb", "-screen", "0", "1000x700x24", "-noreset",
                                 "-nolisten", "tcp"], env, processes, directory)
            fonts = ",".join(str(runtime / "share/fonts/openlook/bdf" / leaf)
                             for leaf in ("misc", "75dpi", "100dpi"))
            fonts += ",/usr/share/fonts/X11/misc,built-ins"
            env["DISPLAY"] = start_server(
                ["Xephyr", "-screen", "900x650", "-noreset", "-ac",
                 "-nolisten", "tcp", "-fp", fonts],
                dict(env, DISPLAY=host), processes, directory)
            executable = build / "tests/utf8_panel_test"
            fit_test = build / "tests/panel_fit_test"
            if fit_test.exists():
                subprocess.run([fit_test], env=dict(env, OPENLOOK_UTF8="0"),
                               check=True, timeout=20)
            subprocess.run([executable], env=dict(env, OPENLOOK_UTF8="0"),
                           check=True, timeout=20)
            if args.debug:
                subprocess.run(["gdb", "-batch", "-ex", "run", "-ex", "bt",
                                "--args", executable], env=env, timeout=30)
                return
            client = subprocess.Popen([executable], env=env, stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE, bufsize=0)
            processes.append(client)
            print(line(client))
            ready = line(client).split()
            assert ready[0] == "READY", ready
            window = ready[1]

            def run(*args):
                subprocess.run(args, env=env, check=True, timeout=10)

            def command(text, expected):
                client.stdin.write((text + "\n").encode())
                response = line(client)
                actual = response.split(" ")[1]
                assert bytes.fromhex(actual).decode() == expected, (text, expected, response)
                return int(response.split(" ")[2])

            time.sleep(0.3)
            run("xdotool", "windowfocus", "--sync", window)
            for layout, key, expected in (
                    ("us", "a", "a"), ("gb", "sterling", "£"),
                    ("de", "adiaeresis", "ä"), ("fr", "eacute", "é"),
                    ("it", "ograve", "ò"), ("es", "ntilde", "ñ"),
                    ("si", "ccaron", "č")):
                run("setxkbmap", "-layout", layout, "-variant", "")
                command("reset", "")
                run("xdotool", "key", key)
                time.sleep(0.1)
                command("get", expected)
            run("setxkbmap", "-layout", "de", "-variant", "")
            command("reset", "")
            run("xdotool", "key", "ISO_Level3_Shift+e")
            time.sleep(0.1)
            command("get", "€")
            print("All seven keyboard layouts and AltGr: real XIM input passed")
            run("setxkbmap", "-layout", "us", "-variant", "intl")
            command("reset", "")
            run("xdotool", "key", "dead_acute", "e")
            time.sleep(0.1)
            command("get", "é")
            run("setxkbmap", "-layout", "us", "-variant", "", "-option",
                "compose:rwin")
            command("reset", "")
            run("xdotool", "key", "Multi_key", "c", "less")
            time.sleep(0.1)
            command("get", "č")
            run("xdotool", "key", "BackSpace")
            time.sleep(0.1)
            command("get", "")
            command("set ačšž", "ačšž")
            run("xdotool", "key", "Left", "BackSpace")
            time.sleep(0.1)
            command("get", "ačž")
            command("reset", "")
            run("xdotool", "key", "Multi_key", "z", "z")
            time.sleep(0.1)
            command("get", "ž" * 80)
            command("set ačšž", "ačšž")
            client.stdin.write(b"point 3\n")
            point = line(client).split()
            assert point[0] == "POINT"
            run("xdotool", "mousemove", "--window", window, point[1], point[2],
                "click", "1")
            time.sleep(0.1)
            assert command("get", "ačšž") == 3
            print("Dead keys, Compose overflow, mouse hit testing and character edits passed")
            for target, data, expected in (
                    ("UTF8_STRING", "žluťoučký čšž".encode(), "žluťoučký čšž"),
                    ("STRING", b"caf\xe9", "café"),
                    ("UTF8_STRING", b"\xed\xa0\x80", ""),
                    ("UTF8_STRING", b"word\t\t", "word ")):
                if target == "STRING":
                    owner = subprocess.Popen([executable, "--latin-owner"],
                                             env=env, stdout=subprocess.PIPE, bufsize=0)
                    processes.append(owner)
                    assert line(owner) == "OWNER"
                else:
                    owner = subprocess.Popen(
                        ["xclip", "-quiet", "-selection", "clipboard", "-target", target],
                        env=env, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL)
                    processes.append(owner)
                    owner.stdin.write(data)
                    owner.stdin.close()
                    # Wait until xclip owns the clipboard.
                    for _ in range(100):
                        got = subprocess.run(
                            ["xclip", "-out", "-selection", "clipboard", "-target", target],
                            env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                            timeout=10).stdout
                        if got == data:
                            break
                        time.sleep(0.1)
                    assert got == data, (target, data, got)
                command("reset", "")
                command("paste", expected)
                if not expected:
                    command("set keep čšž", "keep čšž")
                    command("select", "keep čšž")
                    command("paste", "keep čšž")
                owner.terminate()
                owner.wait(timeout=5)
            command("set čšž", "čšž")
            command("copy", "čšž")
            exported = subprocess.check_output(
                ["xclip", "-out", "-selection", "clipboard", "-target", "UTF8_STRING"],
                env=env, timeout=10)
            assert exported.decode() == "čšž"
            print("External UTF-8 and Latin-1 clipboard transfers and malformed data passed")
            command("set čšžČŠŽ — £ äöüß éçœ àìò áñ", "čšžČŠŽ — £ äöüß éçœ àìò áñ")
            if subprocess.run(["sh", "-c", "command -v import"],
                              stdout=subprocess.DEVNULL).returncode == 0:
                run("import", "-window", "root", str(build / "utf8-panel.png"))
            client.stdin.write(b"quit\n")
            assert line(client) == "CLOSED"
            assert client.wait(timeout=10) == 0
            print("Normal client shutdown passed")
        finally:
            for process in reversed(processes):
                if process.poll() is None:
                    process.terminate()
                    process.wait(timeout=10)


if __name__ == "__main__":
    main()
