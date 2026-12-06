/* Private UTF-8 helpers. Public XView/OLGX layouts remain unchanged. */
#ifndef OL_UTF8_H
#define OL_UTF8_H
#include <stddef.h>
#include <stdint.h>
#include <X11/Xlib.h>

int ol_utf8_enabled(void);
int ol_utf8_init(void);
int ol_utf8_decode(const char *s, size_t len, uint32_t *cp);
int ol_utf8_valid(const char *s, size_t len);
size_t ol_utf8_prefix(const char *s, size_t len);
int ol_utf8_floor(const char *s, int pos);
int ol_utf8_next(const char *s, int pos);
int ol_utf8_prev(const char *s, int pos);
int ol_utf8_width(Display *dpy, Font font, const char *s, int len);
/* Return fontset logical text bounds (relative to the baseline), or zero if
 * the fontset or UTF-8 input is unavailable. Does not retain the text. */
int ol_utf8_extents(Display *dpy, Font font, const char *s, int len,
                    XRectangle *logical);
void ol_utf8_draw(Display *dpy, Drawable win, Font font, GC gc,
                  int x, int y, const char *s, int len);
void ol_utf8_close(Display *dpy);
void ol_utf8_forget_font(Display *dpy, Font font);
#endif
