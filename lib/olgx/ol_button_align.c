/* Non-standard aligned button labels. Geometry and states use the original
 * renderer; private text GCs prevent clipping changes leaking to other widgets. */
#include "ol_button_.h"
#include "ol_init_.h"
#include "ol_utf8.h"
#include <limits.h>
#include <string.h>
#ifdef OW_I18N
#include <wchar.h>
#endif

static int
alignment_offset(int space, int alignment, int start, int end)
{
    if (space <= 0 || alignment == start)
        return 0;
    return alignment == end ? space : space / 2;
}

/* Use the same font and encoding as olgx_draw_text, including UTF-8 fallback. */
static int
label_bounds(Graphics_info *info, void *label, int state, XRectangle *logical)
{
#ifdef OW_I18N
    if (Olgx_Flags(info) & OLGX_FONTSET) {
        XRectangle ink;
        if (state & OLGX_LABEL_IS_WCS) {
            size_t length = wcslen(label);
            if (length > INT_MAX) return 0;
            XwcTextExtents(TextFont_Set(info), label, (int)length, &ink, logical);
        } else {
            size_t length = strlen(label);
            if (length > INT_MAX) return 0;
            XmbTextExtents(TextFont_Set(info), label, (int)length, &ink, logical);
        }
        return 1;
    }
#else
    (void)state;
#endif
    size_t length = strlen(label);
    if (!length || length > INT_MAX) return 0;
    XFontStruct *font = TextFont_Struct(info);
    if (!font) return 0;
#ifndef OW_I18N
    if (ol_utf8_enabled())
        return ol_utf8_extents(info->dpy, font->fid, label, (int)length, logical);
#endif
    int width = XTextWidth(font, label, (int)length);
    if (width < 0 || width > USHRT_MAX) return 0;
    *logical = (XRectangle){0, -font->ascent, width,
                           font->ascent + font->descent};
    return 1;
}

static void
draw_label(Graphics_info *info, Window win, void *label, int state,
           XRectangle clip, int x, int baseline)
{
    int index = !info->three_d && (state & OLGX_INVOKED) ?
                OLGX_TEXTGC_REV : OLGX_TEXTGC;
    if (!info->gc_rec[index])
        olgx_initialise_gcrec(info, index);
    GC gc = XCreateGC(info->dpy, win, 0, NULL);
    if (!gc) return;
    XCopyGC(info->dpy, info->gc_rec[index]->gc,
        GCFunction | GCPlaneMask | GCForeground | GCBackground | GCFont |
        GCSubwindowMode, gc);
    XSetClipRectangles(info->dpy, gc, 0, 0, &clip, 1, Unsorted);
#ifdef OW_I18N
    if (Olgx_Flags(info) & OLGX_FONTSET) {
        if (state & OLGX_LABEL_IS_WCS)
            XwcDrawString(info->dpy, win, TextFont_Set(info), gc, x, baseline,
                          label, (int)wcslen(label));
        else
            XmbDrawString(info->dpy, win, TextFont_Set(info), gc, x, baseline,
                          label, (int)strlen(label));
    } else
#else
    if (ol_utf8_enabled())
        ol_utf8_draw(info->dpy, win, TextFont_Struct(info)->fid, gc,
                     x, baseline, label, (int)strlen(label));
    else
#endif
        XDrawString(info->dpy, win, gc, x, baseline, label, (int)strlen(label));
    XFreeGC(info->dpy, gc);
}

void
olgx_draw_button_aligned(Graphics_info *info, Window win,
    int x, int y, int width, int height, void *label, int state,
    int valign, int halign)
{
    if (!info || width <= 0 || height < 0) return;
    int actual_height = height ? height : Button_Height(info);
    int room = width - 2 * info->endcap_width;
    /* The legacy fixed-height glyph builder uses a finite 128-glyph buffer.
     * Reject dimensions it cannot safely represent, also avoiding negative
     * X rectangle dimensions for undersized variable-height buttons. */
    if (room <= 0 || room > (STRING_SIZE - 6) * 16 || actual_height < 7 ||
        actual_height > SHRT_MAX) return;
    if (!label || (state & (OLGX_LABEL_IS_PIXMAP | OLGX_LABEL_IS_XIMAGE))) {
        olgx_draw_button(info, win, x, y, width, height, label, state);
        return;
    }
    olgx_draw_button(info, win, x, y, width, height, NULL,
                     state & ~OLGX_INACTIVE);
    if (state & OLGX_MENU_MARK) room -= info->mm_width;
    XRectangle logical;
    if (room > 0 && label_bounds(info, label, state, &logical)) {
        int more = (state & OLGX_MORE_ARROW) && logical.width > room &&
                   room > info->mm_width + 1;
        int text_room = room - (more ? info->mm_width + 1 : 0);
        XRectangle clip = {x + info->endcap_width, y + 2,
                           text_room, actual_height - 4};
        int left = clip.x - logical.x + alignment_offset(
            text_room - logical.width, halign, OLGX_ALIGN_LEFT, OLGX_ALIGN_RIGHT);
        int baseline = clip.y - logical.y + alignment_offset(
            clip.height - logical.height, valign, OLGX_ALIGN_TOP, OLGX_ALIGN_BOTTOM);
        draw_label(info, win, label, state, clip, left, baseline);
        if (more && info->mm_height <= clip.height)
            olgx_draw_menu_mark(info, win, clip.x + room - info->mm_width,
                clip.y + alignment_offset(clip.height - info->mm_height,
                    valign, OLGX_ALIGN_TOP, OLGX_ALIGN_BOTTOM),
                OLGX_HORIZ_MENU_MARK, 1);
    }
    if (state & OLGX_INACTIVE)
        olgx_stipple_rect(info, win, x, y, width,
                          height ? height + 1 : Button_Height(info));
}
