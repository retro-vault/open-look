"""Verify CLI/session settings and real controls on isolated Xvfb + Xephyr.

Requires all seven UTF-8 locales and the regional_props_test CMake target.
Run: python3 tests/run-regional.py --build build/regional
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run(args, env, success=True):
    result = subprocess.run([str(x) for x in args], env=env, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            timeout=30)
    if success:
        assert result.returncode == 0, (args, result.stdout, result.stderr)
    else:
        assert result.returncode != 0, (args, result.stdout)
    return result


def start_server(command, env, processes, directory):
    number = directory / f"display-{len(processes)}"
    log = directory / f"server-{len(processes)}.log"
    with number.open("w+") as descriptor, log.open("w") as output:
        server = subprocess.Popen(
            command + ["-displayfd", str(descriptor.fileno())], env=env,
            pass_fds=(descriptor.fileno(),), stdout=output, stderr=output)
    processes.append(server)
    for _ in range(100):
        value = number.read_text().strip()
        if value:
            return ":" + value
        if server.poll() is not None:
            raise AssertionError(log.read_text())
        time.sleep(0.05)
    raise AssertionError("X server did not become ready")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    build = args.build.resolve()
    runtime = build / "runtime"
    cli = runtime / "bin/openlook-regional"
    profiles = ("us", "gb", "de", "fr", "it", "es", "si")
    locales = ("en_US.UTF-8", "en_GB.UTF-8", "de_DE.UTF-8", "fr_FR.UTF-8",
               "it_IT.UTF-8", "es_ES.UTF-8", "sl_SI.UTF-8")
    processes = []
    with tempfile.TemporaryDirectory(prefix="openlook-regional-") as temporary:
        directory = Path(temporary)
        env = dict(os.environ, HOME=str(directory), XDG_CONFIG_HOME=str(directory / "config"),
                   OPENWINHOME=str(runtime), LD_LIBRARY_PATH=str(runtime / "lib"),
                   LANG="C", LC_ALL="C", TZ="UTC", XV_USE_XGETVISUALINFO_ALL="1")
        env.pop("DISPLAY", None)
        config = directory / "config/openlook/internationalization.conf"
        try:
            before = run([cli, "--session", "/usr/bin/env"], env).stdout
            assert "LC_ALL=C\n" in before and not config.exists()
            for profile, locale in zip(profiles, locales):
                run([cli, "--set", profile], env)
                # Exercise environment setup without applying a keyboard to a host display.
                child = run([cli, "--session", "/usr/bin/env"], env).stdout
                for key in ("LC_TIME", "LC_NUMERIC", "LC_MONETARY"):
                    assert f"{key}={locale}\n" in child
                assert "LC_CTYPE=C\n" in child and "LC_MESSAGES=C\n" in child
                assert "LC_ALL=" not in child
            original = config.read_bytes()
            run([cli, "--keyboard", "gb", "--apply-keyboard"], env, success=False)
            assert config.read_bytes() == original
            run([cli, "--keyboard", "$(touch BAD)"], env, success=False)
            assert config.read_bytes() == original
            assert config.stat().st_mode & 0o777 == 0o600
            # Empty LOCPATH deliberately makes the non-C locales unavailable.
            empty = directory / "empty-locales"
            empty.mkdir()
            no_locales = dict(env, LOCPATH=str(empty))
            # Some systems (openSUSE) also search a second, fixed directory.
            probe = "import locale; locale.setlocale(locale.LC_TIME, 'de_DE.UTF-8')"
            if subprocess.run([sys.executable, "-c", probe], env=no_locales,
                              stderr=subprocess.DEVNULL).returncode:
                run([cli, "--set", "de"], no_locales, success=False)
                assert config.read_bytes() == original
                fallback = run([cli, "--session", "/usr/bin/env"], no_locales)
                assert "unavailable" in fallback.stderr and "LC_ALL=C\n" in fallback.stdout
            else:
                print("Skipped missing-locale checks: LOCPATH does not hide the system locales")
            config.write_text("keyboard=$(touch BAD)\n")
            run([cli, "--show"], env, success=False)
            assert "LC_ALL=C\n" in run([cli, "--session", "/usr/bin/env"], env).stdout
            assert not (directory / "BAD").exists()
            config.write_text("keyboard=us\nkeyboard=gb\n")
            run([cli, "--show"], env, success=False)
            config.write_bytes(original)
            run([cli, "--set", "system"], env)
            assert "LC_ALL=C\n" in run([cli, "--session", "/usr/bin/env"], env).stdout
            print("All presets: persistence, mixed locales, LC_ALL, validation and fallback passed")

            # Old files inherit TZ; explicit choices use zoneinfo/DST rules.
            config.write_text('keyboard=system\ntime=system\nnumeric=system\ncurrency=system\n')
            assert 'timezone=system\n' in run([cli, '--show'], env).stdout
            assert 'TZ=UTC\n' in run([cli, '--session', '/usr/bin/env'], env).stdout
            zones = {'UTC': ('12:00 +0000', '12:00 +0000'),
                     'Europe/London': ('12:00 +0000', '13:00 +0100'),
                     'Europe/Ljubljana': ('13:00 +0100', '14:00 +0200'),
                     'America/New_York': ('07:00 -0500', '08:00 -0400'),
                     'Asia/Tokyo': ('21:00 +0900', '21:00 +0900')}
            for zone, expected in zones.items():
                run([cli, '--timezone', zone], env)
                for date, value in zip(('2026-01-15', '2026-07-15'), expected):
                    actual = run([cli, '--session', 'date', '-d', date + ' 12:00:00 UTC',
                                  '+%H:%M %z'], env).stdout.strip()
                    assert actual == value, (zone, date, actual)
            original_zone = config.read_bytes()
            for zone in ('../../etc/passwd', '/etc/localtime', 'zone.tab',
                         'Missing/Zone', 'UTC0', '$(touch BAD)'):
                run([cli, '--timezone', zone], env, success=False)
                assert config.read_bytes() == original_zone
            # Locale presets leave the independently selected timezone intact.
            run([cli, '--set', 'gb'], env)
            assert 'timezone=Asia/Tokyo\n' in run([cli, '--show'], env).stdout
            run([cli, '--timezone', 'system'], env)
            assert 'TZ=UTC\n' in run([cli, '--session', '/usr/bin/env'], env).stdout
            config.write_text('timezone=UTC\ntimezone=Europe/London\n')
            run([cli, '--show'], env, success=False)
            config.write_text('timezone=Missing/Zone\n')
            missing = run([cli, '--session', '/usr/bin/env'], env)
            assert 'TZ=UTC\n' in missing.stdout and 'unavailable' in missing.stderr
            run([cli, '--set', 'system'], env)
            print('Timezone persistence, old-file compatibility, DST, validation and inheritance passed')

            host = start_server(["Xvfb", "-screen", "0", "1100x800x24", "-noreset",
                                 "-nolisten", "tcp"], env, processes, directory)
            fonts = ",".join(str(runtime / "share/fonts/openlook/bdf" / leaf)
                             for leaf in ("misc", "75dpi", "100dpi")) + ",built-ins"
            nested = start_server(["Xephyr", "-screen", "1000x700", "-noreset", "-ac",
                                   "-nolisten", "tcp", "-fp", fonts],
                                  dict(env, DISPLAY=host), processes, directory)
            env["DISPLAY"] = nested
            run(["setxkbmap", "-layout", "us", "-variant", "intl", "-option", "",
                 "-option", "compose:rwin"], env)
            xdefaults = directory / ".Xdefaults"
            xdefaults.write_text("! Keep this comment\nOpenWindows.Scale: medium\n")
            result = run([build / "tests/regional_props_test"], env)
            print(result.stdout, end="")
            assert xdefaults.read_text().startswith("! Keep this comment\n")
            mapping = run(["setxkbmap", "-query"], env).stdout
            assert "compose:rwin" in mapping and "intl" not in mapping
            # A fresh session restores the saved layout after an external change.
            run(["setxkbmap", "-layout", "us"], env)
            run([cli, "--session", "/bin/true"], env)
            assert "layout:     si" in run(["setxkbmap", "-query"], env).stdout
            run([cli, "--set", "system"], env)
            run(["setxkbmap", "-layout", "fr"], env)
            run([cli, "--session", "/bin/true"], env)
            assert "layout:     fr" in run(["setxkbmap", "-query"], env).stdout
            print("Reset, defaults, preserved Compose, variant reset and session restoration passed")

            # F5 execs olwm directly. Its menu children must receive saved TZ.
            run([cli, '--timezone', 'Europe/Ljubljana'], env)
            probe = directory / 'timezone-probe.sh'
            probe.write_text('#!/bin/sh\nprintf "%s\\n" "$TZ" > "$HOME/menu-timezone"\n'
                             'date -d "2026-07-15 12:00:00 UTC" "+%H:%M %z" >> "$HOME/menu-timezone"\n')
            menu = directory / 'menu'
            menu.write_text(f'"Timezone" TITLE\n"Check timezone" DEFAULT /bin/sh "{probe}"\n')
            xdefaults.write_text('OpenWindows.ServerGrabs: False\n')
            with (directory / 'olwm.log').open('w') as log:
                wm = subprocess.Popen([str(runtime / 'bin/olwm')],
                    env=dict(env, OLWMMENU=str(menu), XENVIRONMENT=str(xdefaults)),
                    stdout=log, stderr=log)
            processes.append(wm)
            for _ in range(100):
                if '_SUN_OL_WIN_ATTR_5' in run(['xprop', '-root', '_SUN_WM_PROTOCOLS'], env).stdout:
                    break
                assert wm.poll() is None
                time.sleep(0.05)
            else:
                raise AssertionError('olwm did not become ready')
            run(['xdotool', 'mousemove', '100', '100', 'click', '3'], env)
            time.sleep(0.15)
            run(['xdotool', 'key', 'Return'], env)
            report = directory / 'menu-timezone'
            for _ in range(100):
                if report.exists() and len(report.read_text().splitlines()) == 2:
                    break
                time.sleep(0.05)
            assert report.read_text() == 'Europe/Ljubljana\n14:00 +0200\n'
            print('Direct olwm/F5 startup: desktop-menu child timezone and local time passed')
        finally:
            for process in reversed(processes):
                process.terminate()
                process.wait(timeout=10)


if __name__ == "__main__":
    main()
