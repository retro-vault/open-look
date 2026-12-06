# Cmdtool terminal

The default `cmdtool` is a native OPEN LOOK window containing an XView canvas,
a real pseudo-terminal and an xterm-compatible screen model. It sets
`TERM=xterm-256color` and `COLORTERM=truecolor` for the child. UTF-8 input and
rendering are enabled independently of the toolkit's `OPENLOOK_UTF8` panel flag.

`cmdtool --legacy` retains the original editable transcript; `shelltool` selects
the historical terminal as well. Both use `TERM=sun-cmd`. Existing XView TTY,
TTYSW and TERMSW APIs and structure layouts are preserved. The new terminal is
private to cmdtool and does not upgrade applications embedding legacy widgets.

## Shell and keyboard behavior

The shell supplies command history, completion, search and line editing. Its
configuration determines bindings and persistent history. The terminal's
10,000-line scrollback records output only; it is not an editable transcript
and does not persist between launches.

| Input | Behavior |
| --- | --- |
| Up/Down | Sent to the shell/program; usually history navigation at a shell prompt |
| Left/Right, Home/End, Insert/Delete, Page Up/Down, F1–F12 | Encoded for the active terminal mode, including supported modifiers |
| Tab, Ctrl-R, Ctrl-A/E/U/K/W, Alt-B/F | Sent to the shell for completion, search and editing |
| Ctrl-C, Ctrl-D | Usual PTY/shell interrupt and end-of-input behavior |
| Ctrl-Shift-C / Ctrl-Shift-V | Copy selected text / paste clipboard |
| Middle-click / Shift-Insert | Paste the primary selection |
| Shift-PageUp/Down, mouse wheel | Browse scrollback; mouse reporting takes precedence for applications using it |
| Shift with mouse selection | Select terminal text despite application mouse reporting |
| Ctrl-click on an OSC 8 link | Open an HTTP(S) link; hovering shows its URL in the footer |

Application cursor/keypad modes, mouse reporting, alternate screens and
bracketed paste are handled. XIM supplies UTF-8 text with Compose/dead-key input;
AltGr text remains distinct from Alt shortcuts. Full-screen programs receive
the terminal's current dimensions through PTY resize notifications.

Examples:

```sh
cmdtool                         # $SHELL, then /bin/bash or /bin/sh fallback
cmdtool -L                      # login shell
cmdtool -Ww 110 -Wh 45           # columns and rows
cmdtool -e vim file.txt
cmdtool -I 'printf "hello\\n"'
cmdtool --legacy                # original editable command pane
```

Standard XView positioning and `-fg`/`-bg` options remain available. The
`cmdtool.terminalFont` X resource accepts a Pango font description, default
`Fira Code 11`.

## Rendering and Unicode scope

The renderer supports 256-color and RGB output, bold/italic/dim/strike/overline,
colored single/double/curly/dotted/dashed underlines, box/block/shade symbols,
font ligatures, CJK, Nerd Font icons and joined color emoji. Pango/Cairo and
Fontconfig supply shaping and fallback. Install Fira Code, Noto CJK and Noto
Color Emoji; the packaged Symbols Nerd Font Mono is registered privately by
cmdtool. Core X11 fonts are still required for its OPEN LOOK frame and toolkit.

Emoji handling is general rather than a lookup of test examples. It combines
supported variation selectors, skin-tone modifiers, ZWJ sequences and regional
indicator pairs. This is not complete Unicode grapheme segmentation: keycaps,
subdivision flags, some newer combinations and complex width cases remain
incomplete. Glyph availability also depends on installed font versions. The
fixed terminal cell grid does not promise full bidirectional text layout.

Passing the bundled visual test demonstrates its covered examples, not every
xterm escape sequence, Unicode sequence or graphics-protocol extension.

## Inline images

Cmdtool decodes Sixel and the inline-data subset of Kitty graphics. Kitty
supports RGB, RGBA and PNG payloads, chunking, zlib compression, display and
deletion. File-path/shared-memory transfers and animation are not implemented.
Image dimensions are bounded to 4096 on each axis and 4,194,304 pixels per
image, with at most 64 images and 32 MiB of decoded pixels per screen image list. Clearing
the screen removes displayed images; alternate-screen transitions preserve
the primary screen's images separately.

Run these inside the terminal with ImageMagick's Sixel encoder (included in the
development image):

```sh
convert picture.png -resize '640x480>' sixel:-
convert photo.jpg -resize '640x480>' sixel:-
```

PNG can also be sent by an encoder using Kitty's inline PNG transfer. JPEG
must first be converted to a supported payload such as Sixel or PNG. Printing
raw PNG/JPEG file bytes with `cat` does not display the image.

## Implementation boundaries

| Source | Responsibility |
| --- | --- |
| [terminal.c](../../apps/cmdtool/terminal.c) | Canvas lifecycle, PTY child, notifier I/O, resize, selections and cleanup |
| [terminal-input.c](../../apps/cmdtool/terminal-input.c) | XIM, keys, mouse, paste and terminal input modes |
| [terminal-draw.c](../../apps/cmdtool/terminal-draw.c) | Pango/Cairo text, grid, cursor, attributes and images |
| [terminal-model.c](../../apps/cmdtool/terminal-model.c) | libvterm integration, bounded scrollback and screen state |
| [terminal-escape.c](../../apps/cmdtool/terminal-escape.c) | Streaming extended attributes, links, emoji and image framing |
| [terminal-images.c](../../apps/cmdtool/terminal-images.c) | Bounded Sixel/Kitty decoding and image storage |

The model has no XView dependency and can be tested without a display.
Build dependencies are libvterm >= 0.1.4, Pango/Cairo, Fontconfig, libsixel,
libpng and zlib, in addition to the normal XView dependencies. The host needs
an `xterm-256color` terminfo entry for programs that consult the database;
the Docker image installs `ncurses-term`. OpenLook also installs its legacy
`sun-cmd` entry.

## Verification

Inside cmdtool in Docker, run `terminal-test` from any directory. The image
installs the pinned, unmodified [terminal.ninja fixture](../../tests/data/terminal-ninja-test.sh)
as `/usr/local/bin/terminal-test`; it runs without downloading anything.
It is a development-image utility, not part of the runtime installation tree.
Enlarge the window and inspect symbols, colors, styling, links and images.

Automated checks in the development environment:

```sh
cmake --build build/docker --target terminal_model_test cmdtool
build/docker/tests/terminal_model_test
python3 tests/run-terminal.py --build build/docker
```

The UI runner starts isolated Xvfb/Xephyr displays, exercises actual shell
history/completion, control keys, modified keys, German AltGr/dead keys, Vim,
clipboard, links, resize, scrollback and normal shutdown, including repeated
immediate window closes with a live PTY child. Browser launches are
stubbed. Its visual output is `build/docker/terminal-test/terminal-ninja.png`.
The model checks streamed sequences, colors, extended attributes, Unicode,
screen/history transitions, images and rejected oversized payloads.
See [testing.md](../testing.md) for the surrounding build and package checks.
