# Non-standard OLGX button text alignment

`<olgx/olgx.h>` exposes an opt-in extension in both shared and static `libolgx`:

```c
void olgx_draw_button_aligned(Graphics_info *info, Window win,
    int x, int y, int width, int height, void *label, int state,
    int valign, int halign);
```

The first eight arguments have the same meaning as `olgx_draw_button`.
The final arguments select vertical alignment first, horizontal alignment second:

| Argument | Values | Default |
| --- | --- | --- |
| `valign` | `OLGX_ALIGN_TOP`, `OLGX_ALIGN_CENTER`, `OLGX_ALIGN_BOTTOM` | Center |
| `halign` | `OLGX_ALIGN_LEFT`, `OLGX_ALIGN_CENTER`, `OLGX_ALIGN_RIGHT` | Center |

`OLGX_ALIGN_CENTER` is zero. Pass `0, 0` for the default; unrecognized values
also fall back to center independently on each axis. Both arguments are required
in C. For example:

```c
/* Centered in both directions. */
olgx_draw_button_aligned(info, window, 20, 20, 180, 60,
    "Apply", OLGX_NORMAL, 0, 0);

/* Bottom-right label. */
olgx_draw_button_aligned(info, window, 20, 100, 180, 60,
    "Apply", OLGX_NORMAL, OLGX_ALIGN_BOTTOM, OLGX_ALIGN_RIGHT);
```

Height zero selects `Button_Height(info)`. Text alignment uses the font's logical
text bounds within the button's endcaps and a two-pixel top/bottom inset. A menu
mark reserves space on the right. Labels larger than this area are placed at
its origin and clipped; an `OLGX_MORE_ARROW` indicator uses reserved space when
it fits. The original 2D/3D, invoked, default, busy and inactive styling remains
available. Inactive stippling is applied once after the text is drawn.

The extension uses the existing text encoding and font settings, including
the opt-in `OPENLOOK_UTF8=1` fontset path. Private text graphics contexts keep
the clipping rectangle from affecting subsequent drawing. Pixmap and XImage
labels use the standard button renderer and ignore the text alignment arguments.
Invalid/tiny geometry and widths exceeding the legacy glyph buffer's safe
capacity are ignored (the interior width must be at most 1952 pixels).

`olgx_draw_button` retains its historical placement and signature. No public
structure layout or existing symbol changes. This is a drawing API extension;
it does not add attributes to the XView `PANEL_BUTTON` constructor or change
existing application buttons. The implementation is
[`ol_button_align.c`](../../lib/olgx/ol_button_align.c).

Pixel regression checks cover all nine positions, default/invalid alignments,
2D/3D states, clipped labels, menu marks, image labels and graphics-context
isolation in legacy and UTF-8 modes:

```sh
cmake -S . -B build/docker
cmake --build build/docker --target button_alignment_test
python3 tests/run-button-alignment.py --build build/docker
```

Run these in the development container or an environment providing Xephyr,
Xvfb and the normal build dependencies. The runner starts isolated X servers
with the packaged Open Look fonts and stops them afterward.
