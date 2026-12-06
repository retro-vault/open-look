# Testing OpenLook

Use the development image for the project's build dependencies, fonts, locale
data and X11 test tools. Build it and the full runtime from the repository root:

```sh
bash .vscode/openlook-docker.sh build
```

For the following commands, enter a disposable container with the checkout at
the same absolute path and your user ID, preserving file ownership:

```sh
docker run --rm -it --user "$(id -u):$(id -g)" --env HOME=/tmp \
  --mount "type=bind,src=$PWD,dst=$PWD" --workdir "$PWD" \
  --entrypoint /bin/bash openlook-dev:local
```

These runners create their own Xvfb/Xephyr displays and temporary homes; no
host display socket or host keyboard changes are needed. A native environment
can run the same commands with the dependencies installed and the appropriate
`--build` directory.

## Feature regression checks

Build the normally excluded test executables:

```sh
cmake --build build/docker --target regional_props_test clock_preferences_test \
  utf8_panel_test terminal_model_test button_alignment_test
```

| Area | Command | Coverage |
| --- | --- | --- |
| Regional settings | `python3 tests/run-regional.py --build build/docker` | Seven layouts, formats, persistence, missing locales, LC_ALL, timezone preview/validation, seasonal offsets and olwm inheritance |
| Clock preferences | `build/docker/tests/clock_preferences_test` | Locale-dependent 12/24-hour display, preference round trips and missing/malformed configuration |
| UTF-8 panels | `python3 tests/run-utf8.py --build build/docker` | National keyboards, Compose, editing, selections, invalid input and legacy behavior |
| Terminal model | `build/docker/tests/terminal_model_test` | Stream parsing, colors/styles, Unicode, screen/history and images |
| Terminal UI | `python3 tests/run-terminal.py --build build/docker` | PTY keys, history/completion, clipboard, Vim, visuals, resize and shutdown |
| Button alignment | `python3 tests/run-button-alignment.py --build build/docker` | Nine alignments, defaults, states, clipping, image labels and GC isolation in legacy/UTF-8 modes |
| Computer restart action | `python3 tests/run-restart.py --build build/docker` | Confirmation, cancellation, command arguments and failure handling with a stubbed systemctl |
| Saved layout | `python3 tests/run-session-restore.py --build build/docker` | Save/restore in a fresh session, missing layout and no duplicate restoration on Restart WM |

The restart test never requests a real computer reboot. Native UI tests check normal client close
as well as their feature-specific behavior; killing a client alone is not a
successful close test.

Run `terminal-test` manually inside Docker cmdtool for the visual sample sheet.
Inspect the UI runner's `build/docker/terminal-test/terminal-ninja.png` when
changing rendering. See the [terminal guide](architecture/terminal.md) for
coverage limits and image examples.

## Installation checks

After a full build refreshes `bin/`, run from the host:

```sh
python3 tests/check-install-tree.py bin
bash tests/run-installed-smoke.sh
```

The installed smoke runner mounts only the runtime package and tests into an
isolated, network-disabled container. It installs into that disposable container,
launches the packaged desktop and applications, checks calculator interaction,
saved-layout tooling and normal window close, and saves logs under
`build/installed-smoke/`. The container installs as root; its generated logs
may be root-owned. It does not install into the host system.

Only a full build or the `openlook_stage` target updates `bin/`; building an
individual test or application target updates the development tree only.
GitHub Actions runs the full build, tree validation and installed smoke checks
on matching version tags or manual dispatch. Ordinary branch pushes do not
trigger that workflow.

## Sanitizers

For changes involving parser buffers, image decoding, text storage or lifetimes,
use a separate Debug build with AddressSanitizer and UndefinedBehaviorSanitizer
(`-fsanitize=address,undefined -fno-omit-frame-pointer`). Build only the relevant
targets there, then run the same model/UI tests against that build directory.
Keep the install staging root at the repository's `bin/`; intermediate build
trees may differ. Check normal close paths as well as steady-state rendering,
and record any disabled sanitizer checks rather than claiming they passed.
