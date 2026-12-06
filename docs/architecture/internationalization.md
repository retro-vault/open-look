# Internationalization on Linux

OpenLook should retain Sun's separation of input language, display language,
and regional formats, while using Linux and X11 facilities to implement it.
Keyboard support comes first, regional formats second, and broader character
coverage and translated interfaces follow as needed. Character handling cannot
be deferred when a required keyboard produces characters the toolkit cannot
currently represent.

This document describes the Linux settings implementation and the remaining
character-handling work as of 6 December 2026. Keyboard and format presets and
per-user timezone selection are implemented. An opt-in, API-compatible UTF-8
path covers panel labels and single-line text fields. The modern
[cmdtool terminal](terminal.md) has its own UTF-8 renderer. The interface remains
in English; multiline text editing and legacy terminal widgets still require work.

## The Sun/OpenWindows model

There is a documented Sun convention. OPEN LOOK specifies the interface, while
OpenWindows and XView provide the locale resources and runtime behavior.
Sun's Workspace Properties **Locale** category separates the basic locale,
display language, input language, time/date format, and numeric format.
Installed localizations determine the available choices. Locale changes apply
to newly started applications rather than retroactively changing running ones.
See the [OpenWindows User's Guide](https://docs.oracle.com/cd/E19455-01/806-2901/6jc3a4m0m/index.html).

The corresponding settings in this source tree are:

| Sun concept | XView resource class | Linux counterpart |
| --- | --- | --- |
| Basic locale | `BasicLocale` | `LC_CTYPE`, with `LANG` as the general default |
| Display language | `DisplayLang` | `LC_MESSAGES` and installed message catalogs |
| Input language | `InputLang` | X11 input method and its language; no direct POSIX locale category |
| Time/date format | `TimeFormat` | `LC_TIME` |
| Numeric format | `NumericFormat` | `LC_NUMERIC` |
| Currency formatting | No separate entry in the current locale panel | `LC_MONETARY` |

These are locale selections, not literal date format strings. XView's
[locale table](../../lib/libxview/server/server.c) records the mapping. Older
code also uses `numeric`/`Numeric`; XView accepts that older resource name.
`olwm` has its own historical spellings, including `dateFormat`.

Sun documented resources such as `OpenWindows.BasicLocale` and
`OpenWindows.DisplayLang` in `~/.OWdefaults`, loaded as part of the OpenWindows
environment. Some localized Solaris environments also required an input server
such as `htt` to start before applications. These are historical integration
details, not Linux installation requirements. See the
[Solaris administration guide](https://docs.oracle.com/cd/E19455-01/806-3483/6jckl5t6u/index.html).

Keyboard layout is a separate setting. Selecting an input locale is not
equivalent to selecting QWERTY, QWERTZ, AZERTY, or an AltGr mapping. Sun's
documented **Keyboard** preferences covered behavior such as repeat, key click,
and keyboard equivalents of mouse actions; the locale panel covered language
and notation. See [Workspace Properties categories](https://docs.oracle.com/cd/E19455-01/806-2901/6jc3a4m0p/index.html).

The historical internationalized `olwm` gives command-line locale options
priority over X resources, then falls back to the process locale. It also
restricts mixed locales to compatible character sets. These rules are described
in the [bundled manual](../man/olwm.man), but that manual includes features
which the current build does not enable.

## Implemented settings

Workspace Properties (`props`) now has a **Localization** panel with independent
**Keyboard**, **Date and time**, **Numbers**, **Currency**, and **Timezone** choices. The
interface remains English. Each choice defaults to **Use system settings**.

| Preset | XKB layout | Format locale |
| --- | --- | --- |
| US English | `us` | `en_US.UTF-8` |
| UK English | `gb` | `en_GB.UTF-8` |
| German | `de` | `de_DE.UTF-8` |
| French | `fr` | `fr_FR.UTF-8` |
| Italian | `it` | `it_IT.UTF-8` |
| Spanish | `es` | `es_ES.UTF-8` |
| Slovenian | `si` | `sl_SI.UTF-8` |

**Apply** validates selected format locales, applies the keyboard layout to the
current X11 display, and saves the choices. **Reset** discards uncommitted edits
and reloads saved preferences. Applying Localization does not rewrite
`~/.Xdefaults` or change another Properties category. Other Properties categories
retain their existing X resource behavior.

The keyboard choice replaces the current layout/group list and clears any old
variant, while preserving the keyboard model and XKB options such as Compose.
This first interface offers one national layout at a time. Keep **Use system
settings** to manage multiple layouts, variants, or switching shortcuts externally.
Returning to that choice stops OpenLook overriding the layout on subsequent
logins; it does not attempt to reconstruct the X server's previous keymap.

Format and timezone settings apply to the next desktop start. Existing applications retain
their environment. Selecting a missing locale produces an installation message;
keyboard-only configuration does not require that country's format locale.
The panel previews date/time, decimal punctuation, and the international currency
code. Currency previews illustrate the code and decimal separator, not every
monetary placement/grouping convention.

The [clock](../../apps/clock/clock.c) now initializes `LC_TIME`, uses the locale's
numeric date for its date label, and follows its 12/24-hour convention in digital
and icon displays. Numbers and currency are exported as `LC_NUMERIC` and
`LC_MONETARY` for applications that honor them; this does not retrofit every
legacy application's custom number formatting or translate its interface.

### Persistence and session startup

The shared [regional module](../../apps/common/regional.c) stores data-only
`key=value` entries in:

```text
$XDG_CONFIG_HOME/openlook/internationalization.conf
```

An unset or relative `XDG_CONFIG_HOME` falls back to
`$HOME/.config/openlook/internationalization.conf`. The file contains only the
keys `keyboard`, `time`, `numeric`, and `currency`, with values from the
preset table or `system`, plus `timezone` with an installed IANA zone name or
`system`. Older files without `timezone` inherit the session timezone.
It is parsed without shell evaluation, validated,
and replaced atomically with user-only permissions. A malformed file is reported;
session startup uses inherited settings rather than preventing login.

The [session launcher](../../cmake/openlook-session.in) loads the installed
[environment helper](../../cmake/environment.sh.in), then runs
`openlook-regional --session olwm`. The helper program applies the saved keyboard
and exports valid selected format categories and `TZ` before executing the manager.
Missing locale data or keyboard tools produce diagnostics without blocking the
session. Selected format overrides take precedence over inherited `LC_ALL`;
its effective values are first preserved in the other categories. `LANG`,
character encoding, and message language are otherwise inherited.

This startup path also covers applications subsequently launched by `olwm`.
Applications started by an already-running external launcher inherit that
launcher's environment. `olwm` also loads the saved format and timezone choices
before initializing its environment, so direct F5 launches are covered.
The session helper additionally applies the saved keyboard layout.

### Command-line configuration

The installed helper supports both complete presets and independent choices:

```sh
openlook-regional --list
openlook-regional --show
openlook-regional --set us
openlook-regional --set gb --apply-keyboard
openlook-regional --keyboard si --time gb --numeric si --currency si
openlook-regional --list-timezones
openlook-regional --timezone Europe/Ljubljana
```

A setting command saves preferences. `--apply-keyboard` additionally changes the
current X11 mapping. For example, `--keyboard de --apply-keyboard` changes only
the keyboard selection, leaving the other saved choices intact. `--set system`
removes all OpenLook overrides, including timezone, for future sessions.
Other `--set` profiles leave the timezone unchanged. After saving formats or timezone, log in
again or launch an individual program through the helper:

```sh
openlook-regional --session clock
```

The runtime requires `setxkbmap` and the system XKB database to apply layouts.
On Debian/Ubuntu these are supplied by `x11-xkb-utils` and `xkb-data`. Generate
only the desired format locales with the distribution's locale tools; OpenLook
neither installs locale packages nor changes system-wide defaults.

### Per-user timezone

Properties → Localization includes a timezone menu with inherited settings,
UTC and common US/European zones. Other (IANA name) accepts any installed zone,
such as `Asia/Tokyo`. Press Return after editing the custom field to refresh
the preview. Apply validates and saves the selection; Reset and Factory
Settings include timezone. The preview temporarily selects the zone in the
single-threaded Properties process and restores its original `TZ` afterward.

The timezone is independent of keyboard and `LC_TIME`. `TZ=Europe/Ljubljana`,
for example, controls the local clock and daylight-saving transitions while
`LC_TIME=en_GB.UTF-8` controls how that date/time is formatted. Linux's `tzdata`
package supplies the rules and is explicitly installed in the development image.
Only installed TZif files under `/usr/share/zoneinfo` are accepted; absolute
paths, traversal and arbitrary POSIX TZ expressions are rejected.

Apply affects the next desktop start (stop and restart F5 in Docker). The clock,
terminal shells and other applications then inherit `TZ` from `olwm`. Existing
processes keep their environment; for a one-off launch use
`openlook-regional --session clock`. Use system settings preserves the incoming
`TZ`, or uses `/etc/localtime` when it is unset. In Docker this refers to the
container's defaults. No host or container system clock or `/etc/localtime` is
changed, and no administrator permission is required.

The F5 Docker image installs locale data and generates all seven preset locales
during its build. Host locale installations are not visible inside the container.
If an older F5 session reports a missing locale, stop debugging and press F5
again to rebuild the image and recreate the container. The image leaves the
default message language unchanged.

## Configuring Linux defaults and overrides

The following host/session tools remain useful for inherited settings, custom
layouts, or distributions without a configured OpenLook session. English menus,
a Slovenian keyboard, and British date formats are independent choices. Saved
OpenLook selections override these inherited choices at session startup; select
**Use system settings** for any category that should stay externally managed.

### Keyboard layout in the current X11 session

The layout database belongs to X11's
[X Keyboard Extension](https://www.x.org/XKB/), not OpenLook. Inspect it and
select a layout with `setxkbmap`, from a terminal in the intended X session:

```sh
setxkbmap -query
setxkbmap -layout gb
```

Examples of layout identifiers are `us` (US), `gb` (UK), `de` (German), `fr`
(French), `si` (Slovenian), and `hr` (Croatian). These identifiers are not
locale names such as `en_GB.UTF-8`.

For an explicitly configured two-layout setup:

```sh
setxkbmap -model pc105 -layout 'gb,si' -option '' \
    -option 'grp:alt_shift_toggle' -option 'compose:rwin'
```

This example switches layouts with Alt+Shift and assigns Compose to the right
Windows key. Adapt the model, layouts, and keys to the actual keyboard. The
empty `-option` clears previous XKB options; omit it if those options must be
retained. These changes affect the target X server and are not persistent
across a fresh X session. The [setxkbmap manual](https://man.archlinux.org/man/extra/xorg-setxkbmap/setxkbmap.1.en)
describes option accumulation and the distinction from Xwayland, where the
Wayland compositor owns keyboard configuration.

Setting a Compose key does not repair an application's input handling.
Xlib supplies locale-dependent Compose tables and supports user overrides
through `~/.XCompose`; XView still needs a working input-method path to use
that facility reliably. See [Compose(5)](https://xorg.freedesktop.org/archive/X11R7.5/doc/man/man5/Compose.5.html).

For a Xephyr development session, configure its display, not the host display.
Likewise, changing the Linux text-console keymap alone does not demonstrate
that the graphical session has the desired mapping.

### Persistent system defaults

On distributions that support `systemd-localed` keyboard configuration:

```sh
localectl status
sudo localectl --no-convert set-x11-keymap gb pc105
```

This sets an X11 default while avoiding conversion to a console keymap. It is
not a substitute for changing the map in an already running session; log in
again to check the new default. Desktop or user startup settings may override
it. See [localectl(1)](https://man7.org/linux/man-pages/man1/localectl.1.html).

On Debian-family systems, the distribution's supported alternative is:

```sh
sudo dpkg-reconfigure keyboard-configuration
sudo dpkg-reconfigure locales
```

The first configures keyboard defaults in `/etc/default/keyboard`; the second
selects/generates available locales. Distribution releases differ in where
they persist locale defaults, so use their configuration tools rather than
assuming one universal filename. See the
[Debian internationalization reference](https://www.debian.org/doc/manuals/debian-reference/ch08.en.html).

### Regional formats and display language

First inspect installed locales and the environment:

```sh
locale -a
locale
```

Choose installed locale names. For example, a session can use English messages
and Slovenian regional formats:

```sh
unset LC_ALL
export LANG=en_GB.UTF-8
export LC_MESSAGES=en_GB.UTF-8
export LC_TIME=sl_SI.UTF-8
export LC_NUMERIC=sl_SI.UTF-8
export LC_MONETARY=sl_SI.UTF-8
```

`LC_ALL` overrides every individual category, so do not persist it when using
mixed settings. `LANG` supplies defaults for unset categories. Existing
category overrides such as `LC_CTYPE` remain in effect unless changed or
unset. GNU gettext's `LANGUAGE` can additionally affect translated-message
selection; inspect it if messages do not follow the intended language.
Applications must initialize and use their locale for these settings to
affect their output. See [locale(7)](https://man7.org/linux/man-pages/man7/locale.7.html).

For system-wide defaults on a supported systemd setup, an example is:

```sh
sudo localectl set-locale LANG=en_GB.UTF-8 LC_TIME=sl_SI.UTF-8 \
    LC_NUMERIC=sl_SI.UTF-8 LC_MONETARY=sl_SI.UTF-8
```

This does not install missing locale data or alter the environment of running
applications. Timezone and time/date formatting are also separate: choosing
`LC_TIME` does not change the system timezone.

### Starting OpenLook with personal overrides

With `startx`, integrate the desired exports and `setxkbmap` invocation into
`~/.xinitrc` before its final session command. For a default `/usr/local`
installation, a minimal example is:

```sh
#!/bin/sh
unset LC_ALL
export LANG=en_GB.UTF-8
export LC_CTYPE=en_GB.UTF-8
export LC_MESSAGES=en_GB.UTF-8
export LC_TIME=en_GB.UTF-8
export LC_NUMERIC=en_GB.UTF-8
export LC_MONETARY=en_GB.UTF-8
setxkbmap -layout gb
exec /usr/local/bin/openlook-session
```

Adapt the installation prefix and integrate with existing startup commands.
For display-manager logins, use the distribution's documented session
environment/startup mechanism or a configured session wrapper; display managers
do not universally read `~/.xinitrc` or the same shell profile. The packaged
OpenLook desktop entry directly invokes `openlook-session`, which restores saved
OpenLook selections after inheriting these startup settings.

Setting variables in a terminal affects programs subsequently launched from
that terminal, not an already running `olwm` or its future children. Log out
and back in for consistent session settings. The inherited UTF-8 locale is a
configuration choice. Enable the panel UTF-8 implementation explicitly as
described below; the locale alone does not enable it.

X resource files are a separate channel from environment variables. This
launcher does not explicitly merge `~/.OWdefaults` or `~/.Xdefaults`; do not
assume Solaris startup behavior. If managing personal X resources explicitly,
merge them with `xrdb -merge` after the packaged resource merge and before
starting applications. This still cannot activate compiled-out locale code.

## Opt-in UTF-8 panels

Enable UTF-8 for an individual application before it initializes XView:

```sh
OPENLOOK_UTF8=1 props
```

The setting is read once per process. Unset it, or use `OPENLOOK_UTF8=0`, for
legacy Latin-1 behavior. Do not enable it for the entire desktop yet: `TEXTSW`
(the multiline editor used by `textedit`) and `TTYSW`/`TERMSW` still have their
original byte-oriented editing/display engines. Window-manager title drawing
and application code which calls core Xlib drawing functions directly are
also outside this first implementation.

### Implemented behavior

- Panel button/message labels, menu labels, list rows/titles and single-line
  `PANEL_TEXT` values accept UTF-8 strings through their existing attributes.
- XIM supplies UTF-8 keypresses through `Xutf8LookupString`. The code manages
  input contexts, focus, event filtering, overflow buffers and cleanup.
  Xlib's local input method provides Compose and dead-key support when an
  external XIM service is unavailable. This first path uses the
  `XIMPreeditNothing | XIMStatusNothing` style, without an inline preedit UI.
- Text-field insertion, character movement, backspace, forward deletion,
  keyboard/mouse selections and horizontal clipping preserve UTF-8 boundaries.
  Common European combining accents move/delete with their base letter.
  Word navigation retains the existing delimiter-based behavior.
- Clipboard/selection items advertise `UTF8_STRING`. Paste requests UTF-8 first,
  then converts legacy `STRING` (Latin-1) to UTF-8. Outgoing `STRING` is supported
  for ASCII; non-ASCII requestors must use `UTF8_STRING`. The existing selection
  package's limitations for large incremental transfers still apply.
- Invalid UTF-8 is rejected for text-field setters, key commits and paste.
  Invalid label strings are omitted by the renderer. A field storage limit
  truncates a setter/paste at a complete code point; a keyboard commit that
  will not fit is rejected as a unit. A failed UTF-8 paste preserves the
  selected text. Normal field controls such as read-only and notify callbacks
  remain in effect.

The implementation supports the characters needed for US, UK, German, French,
Italian, Spanish and Slovenian input, including `£`, `äöüß`, `éèçœ`, `àìòù`,
`áñ`, and `čšžČŠŽ`. Font coverage still determines which other characters can
be displayed. This is not a full Unicode layout engine: bidirectional text,
complex shaping, emoji sequences and complete Unicode grapheme segmentation
are not implemented. Common combining-accent editing is supported, but there
is no normalization step and font-dependent combining-mark rendering may vary.

### Dependencies and fonts

The panel UTF-8 path needs no new runtime library beyond Xlib and libc;
modern cmdtool has separate dependencies described in [terminal.md](terminal.md).
Linux needs a UTF-8
locale, Xlib locale/Compose data, and X server fonts with Unicode coverage.
Install `xfonts-base` on Debian/Ubuntu (or the distribution's X11 misc bitmap
font package). Ensure its font directory is in the **X server's** font path:

```sh
xset q
# If absent on Debian/Ubuntu, for this display:
xset +fp /usr/share/fonts/X11/misc
xset fp rehash
```

The fontset contains the selected core font and a 13-pixel ISO10646 misc-fixed
fallback. Xlib may choose the Unicode fallback for an entire run, so text in
UTF-8 mode can look different from legacy text. The same fontset measures and
renders the string. Installing a desktop TrueType font alone does not add it
to the core X server font path.

Initialization retains an already active UTF-8 `LC_CTYPE`, otherwise tries the
environment and then `C.UTF-8`. It changes only `LC_CTYPE` in this new path;
regional-format settings and message language remain separate. If a usable
UTF-8 locale cannot be established, a diagnostic is printed and the process
uses legacy text. Failure to open an external input method falls back to local Compose;
if no input context can be opened, Latin-1 keyboard input is converted to UTF-8.

### Compatibility contract

Existing public symbols, function signatures, attribute identifiers,
`Event`, font objects and OLGX public structure layouts are unchanged.
The separate [button alignment extension](button-alignment.md) adds a new
public function without changing the existing button API.
`OW_I18N` is **not** enabled. Fontsets and input contexts live in private caches,
with cleanup tied to fonts, windows and displays.

Existing `char *` values carry UTF-8 only in opted-in applications. Lengths,
storage capacities and text-field positions remain **byte counts**; a
three-letter value such as `čšž` occupies six bytes plus its terminating NUL.
A legacy application which supplies Latin-1 literals must convert those
strings before opting in. Applications which impose their own byte-by-byte
editing or validation rules need their own updates.

Multibyte input is delivered through the existing `event_string(event)`.
Callbacks must inspect that string instead of treating `event_id(event)` as a
Unicode code point. `FONT_INFO` still returns the original `XFontStruct`;
application-owned drawing using `XDrawString` or measuring only that core font
is not automatically upgraded. No UTF-8 file conversion is performed by this
panel implementation.

Implementation: [UTF-8 and font helpers](../../lib/olgx/ol_utf8.c),
[XIM lifecycle](../../lib/libxview/win/win_utf8.c), and
[panel editing helpers](../../lib/libxview/panel/p_utf8.c).

### Verification

Build and run the regression suite in an environment with Xvfb, Xephyr,
`xdotool`, `setxkbmap`, `xclip`, and the fonts above:

```sh
cmake --build build --target utf8_panel_test openlook_resources
python3 tests/run-utf8.py --build build
```

The runner uses fresh nested displays and a temporary home directory. It
checks legacy Latin-1 behavior, all seven keyboard layouts, AltGr, dead keys, Compose and buffer growth,
UTF-8 setter limits, malformed input, combining-accent deletion, undo,
mouse hit testing, selection replacement, notify callbacks, masked/read-only
fields, scrolling, local and external
clipboard transfers, and normal client shutdown. It never changes the active
desktop's keyboard mapping. If ImageMagick is installed, it also saves
`build/utf8-panel.png` for visual inspection.

## Character handling and missing pieces

Keyboard mapping translates a physical key and modifiers into a symbol.
Text input then converts that symbol or a composed sequence into characters.
The widget must store, render, select, edit, and transfer those characters.
Success at the first step is not sufficient for the others.

The default legacy [input path](../../lib/libxview/win/win_input.c) uses
`XLookupString`, whose traditional contract is Latin-1 input. XKB can extend
some lookup behavior, but that does not make byte-oriented widgets Unicode
editors. `č`, `š`, `ž`, `€`, and Cyrillic are examples outside Latin-1. Merely
changing a font or setting `LANG` cannot supply the missing text semantics.
See [XLookupString](https://xorg.freedesktop.org/archive/X11R7.5/doc/man/man3/XLookupString.3.html)
and the [XKB library specification](https://www.x.org/archive/X11R7.7/doc/libX11/XKB/xkblib.html).

The original wider-character implementation is useful reference code, but:

- [xv_i18n.h](../../include/xview/xv_i18n.h) requires `widec.h` and
  `X11/XSunExt.h`, absent from this repository and the inspected Linux build
  environment. It uses Sun-era wide-string functions and input-method extensions.
- The current [source list](../../lib/libxview/sources.cmake) omits the optional
  `misc/convdup.c`, `misc/wckind.c`, `misc/xv_i18n.c`, `misc/xv_path.c`, and
  `panel/p_imcb.c`. Their exclusion matches the original lower-level build;
  enabling the fuller path requires deliberate build integration.
- Other guarded application code has additional dependencies: for example,
  `props.c` includes `mltext/XFontSet.h` under `OW_I18N`. Fixing the first two
  missing headers would not establish that the complete build works.
- Message catalog loading uses a bundled legacy implementation. Modern catalog
  compatibility, locale search paths, and translated resources need separate work.

The inspected [MagnetarRocket source](https://github.com/MagnetarRocket/xview-openlook/tree/ba38b2d5a2a43303f442dd525e07df23836fc0eb)
has the same Sun dependencies. Its
[build configuration](https://github.com/MagnetarRocket/xview-openlook/blob/ba38b2d5a2a43303f442dd525e07df23836fc0eb/xview-base/config/XView.cf)
defaults to internationalization level 3 and describes level 4 as requiring
Solaris headers. It adds historical translation templates and utilities absent
from our tree, not a ready-made Linux Unicode implementation.

Standard X11 font-set/input-method interfaces and libc wide-character/gettext
functions were available in local compile/link probes. The missing work is
primarily integration and porting. Deployment also needs XKB data, installed
locales, Compose data, and fonts covering the intended characters. Simple
Compose input can use Xlib's local input method; more complex language input
may use an external XIM-capable service. Installing a service alone will not
enable the legacy `OW_I18N` path; the opt-in implementation above uses standard Xlib instead.

## Remaining Linux integration

Preserve the recognizable Sun preferences model, with Linux owning the
underlying keyboard and locale data. Implement these changes in priority order:

1. **Keyboard behavior.** Respect the active XKB layout, modifiers, and layout
   changes. Audit AltGr versus Alt/Meta shortcuts and legacy modifier-map writes.
   Extend the implemented single-layout selector with optional model, variant,
   and multiple-layout controls backed by the system XKB database.
2. **Extend UTF-8 beyond panels.** Convert `TEXTSW` and legacy `TTYSW`/`TERMSW`,
   including their offset/index contracts, selection transfers and file I/O.
   Upgrade window-manager title rendering and audit application-owned drawing.
   Add scalable font fallback and richer input-method preedit support before
   considering a session-wide UTF-8 default. Modern cmdtool already uses
   scalable font fallback, but complete Unicode grapheme handling remains work.
3. **Regional formats.** Extend the seven format presets to discover additional
   installed locales. Audit remaining applications and replace hard-coded
   display formats where appropriate.
   Keep machine-readable configuration and data serialization independent of
   localized decimal separators and date presentation.
4. **Additional languages.** Extend font coverage and input-method testing,
   then add translations. Complex-script shaping and bidirectional editing
   require their own assessment; UTF-8 storage does not supply them automatically.

The implemented persistence mechanism applies formats at the next login. A
Properties process cannot change its parent's environment. If applying formats
to future launches within the same session is added, application launchers must
explicitly participate.

Use inherited system/session values as defaults; override only settings the
user has chosen. Keep an explicit compatibility policy for Sun X resources,
including precedence and aliases, rather than letting stale resources silently
override the Linux locale. Keyboard changes can apply to the active X server;
locale and input-method changes should clearly state when applications or the
session must restart. The current UI uses next-login semantics for formats.

## Validation before claiming support

Build `regional_props_test`, then run
`python3 tests/run-regional.py --build build` (substitute the actual build path).
The test requires Xvfb, Xephyr, XKB tools, and all seven generated UTF-8 locales.
It exercises the actual Properties controls and X server mappings in US, UK,
German, French, Italian, Spanish, then Slovenian order. It also checks persistence,
Reset, inherited defaults, Compose preservation, variant clearing, session
restoration, invalid files, absent locales, and `LC_ALL` precedence. Timezone
checks cover installed/custom zones, old configuration compatibility, preview
environment restoration, seasonal UTC offsets and inheritance by applications
launched from a directly started `olwm`.

The clock preferences test checks 12/24-hour behavior for available presets.
Modern cmdtool's keyboard, Unicode and rendering checks are documented in
[terminal.md](terminal.md); the [test guide](../testing.md) lists the runners.
These checks establish settings behavior, not full non-ASCII text editing.
Additional input validation remains necessary:

| Area | Required checks |
| --- | --- |
| Layouts | Required national layouts; layout changes while applications run |
| Modifiers | Shift, Caps Lock, AltGr, Alt/Meta shortcuts, Num Lock and keypad |
| Composition | Dead keys, Compose sequences, focus changes and canceled input |
| Widgets | Panel text fields, text editor, filenames and menu accelerators |
| Character integrity | Insert, cursor movement, deletion, selection, copy/paste, save and reopen |
| Terminal | Separate `cmdtool`/`shelltool` input, output and terminal-encoding checks |
| Formats | Independent time/date, number and currency settings; unchanged machine-readable data |
| Persistence | Fresh login, inherited defaults, personal overrides and installed-prefix startup |

Useful diagnostics are `setxkbmap -query`, `xev`, `locale`, `locale -a`, and
`xrdb -query`. A correct keysym in `xev` verifies mapping only; the same character
must survive entry, editing, display, and storage in an actual XView application.
