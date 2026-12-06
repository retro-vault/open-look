# OpenLook documentation

Start with the [project README](../README.md) for dependencies, installation,
Docker/F5 development, desktop controls and runtime configuration.

## Architecture and configuration

| Document | Scope |
| --- | --- |
| [Internationalization](architecture/internationalization.md) | Sun conventions, Linux keyboards, formats, timezone, opt-in UTF-8 panels and remaining limitations |
| [Terminal](architecture/terminal.md) | Modern cmdtool, keyboard controls, colors, Unicode, fonts, images and legacy compatibility |
| [Button alignment](architecture/button-alignment.md) | Additive OLGX function, alignment arguments, defaults and rendering constraints |
| [Virtual desktops](architecture/virtual-desktops.md) | Window-manager and pager architecture |

## Manuals

Manual sources are installed as section 1 pages under the installation prefix.
For example, use `man cmdtool`, `man props` or `man openlook-regional` after
installation. Historical sections describe the original tools; Linux-specific
sections document current behavior and identify disabled legacy features.

- Desktop: [olwm](man/olwm.man), [olwmslave](man/olwmslave.man),
  [vwm](man/vwm.man), [xtoolplaces](man/xtoolplaces.man).
- Preferences: [props](man/props.man), [openlook-regional](man/openlook-regional.man).
- Applications: [cmdtool](man/cmdtool.man), [clock](man/clock.man),
  [filemgr](man/filemgr.man), [textedit](man/textedit.man), [xcalc](man/xcalc.man).

## Development

- [C coding standards](standards/C-CODING-STYLE.md): compatibility, ownership,
  coding conventions and verification requirements.
- [Testing](testing.md): feature runners, isolated displays, installed-package
  checks and visual terminal tests.

Font redistribution terms and provenance are in
[the terminal font directory](../resources/fonts/terminal/README.txt), and the pinned
terminal.ninja fixture has its own [provenance record](../tests/data/terminal-ninja-test.txt).
