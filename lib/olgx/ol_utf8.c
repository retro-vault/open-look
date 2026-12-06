/* Opt-in UTF-8 decoding and Xlib fontsets; no public structure changes.
 * Fontsets are owned per display and released before XCloseDisplay.
 */
#include "ol_utf8.h"
#include <X11/Xatom.h>
#include <langinfo.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int enabled = -1;

int
ol_utf8_enabled(void)
{
    if (enabled < 0) {
        const char *value = getenv("OPENLOOK_UTF8");
        enabled = value && strcmp(value, "1") == 0;
    }
    return enabled;
}

int
ol_utf8_init(void)
{
    if (!ol_utf8_enabled())
        return 0;
    /* Only character handling changes; numeric configuration parsers must
     * continue to see their original locale. Respect an existing UTF-8 locale. */
    if (strcmp(nl_langinfo(CODESET), "UTF-8") != 0) {
        setlocale(LC_CTYPE, "");
        if (strcmp(nl_langinfo(CODESET), "UTF-8") != 0)
            setlocale(LC_CTYPE, "C.UTF-8");
    }
    if (strcmp(nl_langinfo(CODESET), "UTF-8") != 0 || !XSupportsLocale()) {
        fprintf(stderr, "OpenLook: UTF-8 locale unavailable; using legacy text\n");
        enabled = 0;
    }
    return enabled;
}

int
ol_utf8_decode(const char *s, size_t len, uint32_t *cp)
{
    const unsigned char *p = (const unsigned char *)s;
    uint32_t c;
    int n, i;
    if (!len)
        return 0;
    if (p[0] < 0x80) { *cp = p[0]; return 1; }
    if (p[0] >= 0xc2 && p[0] <= 0xdf) { n = 2; c = p[0] & 31; }
    else if (p[0] >= 0xe0 && p[0] <= 0xef) { n = 3; c = p[0] & 15; }
    else if (p[0] >= 0xf0 && p[0] <= 0xf4) { n = 4; c = p[0] & 7; }
    else return 0;
    if (len < (size_t)n)
        return 0;
    for (i = 1; i < n; i++) {
        if ((p[i] & 0xc0) != 0x80)
            return 0;
        c = (c << 6) | (p[i] & 63);
    }
    if ((n == 3 && c < 0x800) || (n == 4 && c < 0x10000) ||
        (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff)
        return 0;
    *cp = c;
    return n;
}

size_t
ol_utf8_prefix(const char *s, size_t len)
{
    size_t pos = 0;
    uint32_t cp;
    int n;
    while (pos < len && (n = ol_utf8_decode(s + pos, len - pos, &cp)))
        pos += n;
    return pos;
}

int
ol_utf8_valid(const char *s, size_t len)
{
    return ol_utf8_prefix(s, len) == len;
}

static int
combining(uint32_t cp)
{
    /* European combining accents. This is deliberately not a complete
     * Unicode grapheme-break implementation (e.g. emoji ZWJ sequences). */
    return (cp >= 0x300 && cp <= 0x36f) ||
           (cp >= 0x1ab0 && cp <= 0x1aff) ||
           (cp >= 0x1dc0 && cp <= 0x1dff) ||
           (cp >= 0xfe20 && cp <= 0xfe2f);
}

int
ol_utf8_next(const char *s, int pos)
{
    size_t len = strlen(s);
    uint32_t cp;
    int n;
    if (pos < 0) pos = 0;
    if ((size_t)pos >= len) return (int)len;
    n = ol_utf8_decode(s + pos, len - pos, &cp);
    pos += n ? n : 1;
    while ((size_t)pos < len &&
           (n = ol_utf8_decode(s + pos, len - pos, &cp)) && combining(cp))
        pos += n;
    return pos;
}

int
ol_utf8_floor(const char *s, int pos)
{
    int i = 0, next;
    while (s[i] && (next = ol_utf8_next(s, i)) <= pos)
        i = next;
    return i;
}

int
ol_utf8_prev(const char *s, int pos)
{
    return ol_utf8_floor(s, pos > 0 ? pos - 1 : 0);
}

typedef struct font_entry {
    Display *dpy;
    Font font;
    XFontSet set;
    struct font_entry *next;
} Font_entry;
static Font_entry *fonts;

static XFontSet
fontset(Display *dpy, Font font)
{
    Font_entry *entry;
    XFontStruct *core;
    unsigned long atom;
    char *name = NULL, *def, **missing;
    char pattern[2048];
    int count;
    if (!dpy || !font) return NULL;
    for (entry = fonts; entry; entry = entry->next)
        if (entry->dpy == dpy && entry->font == font)
            return entry->set;
    entry = calloc(1, sizeof(*entry));
    if (!entry) return NULL;
    core = XQueryFont(dpy, font);
    if (core && XGetFontProperty(core, XA_FONT, &atom))
        name = XGetAtomName(dpy, atom);
    /* Retain the chosen core font for Latin-1, with a Unicode bitmap
     * fallback for Latin Extended (including Slovenian). */
    snprintf(pattern, sizeof(pattern), "%s,-misc-fixed-medium-r-normal--13-*-*-*-*-*-iso10646-1",
             name ? name : "fixed");
    entry->set = XCreateFontSet(dpy, pattern, &missing, &count, &def);
    if (count) XFreeStringList(missing);
    if (name) XFree(name);
    if (core) XFreeFontInfo(NULL, core, 1);
    entry->dpy = dpy;
    entry->font = font;
    entry->next = fonts;
    fonts = entry;
    return entry->set;
}

int
ol_utf8_width(Display *dpy, Font font, const char *s, int len)
{
    XFontSet set = fontset(dpy, font);
    if (len <= 0 || !set || !ol_utf8_valid(s, (size_t)len)) return 0;
    return Xutf8TextEscapement(set, s, len);
}

void
ol_utf8_draw(Display *dpy, Drawable win, Font font, GC gc,
             int x, int y, const char *s, int len)
{
    XFontSet set = fontset(dpy, font);
    if (len > 0 && set && ol_utf8_valid(s, (size_t)len))
        Xutf8DrawString(dpy, win, set, gc, x, y, s, len);
}

int
ol_utf8_extents(Display *dpy, Font font, const char *s, int len,
                XRectangle *logical)
{
    XFontSet set = fontset(dpy, font);
    XRectangle ink;
    if (len <= 0 || !set || !ol_utf8_valid(s, (size_t)len))
        return 0;
    Xutf8TextExtents(set, s, len, &ink, logical);
    return 1;
}

void
ol_utf8_forget_font(Display *dpy, Font font)
{
    Font_entry **link = &fonts, *entry;
    while ((entry = *link)) {
        if (entry->dpy != dpy || (font && entry->font != font)) {
            link = &entry->next;
            continue;
        }
        *link = entry->next;
        if (entry->set) XFreeFontSet(dpy, entry->set);
        free(entry);
    }
}

void
ol_utf8_close(Display *dpy)
{
    ol_utf8_forget_font(dpy, None);
}
