/* Private XIM context lifecycle for the opt-in UTF-8 input path. */
#ifndef WIN_UTF8_H
#define WIN_UTF8_H
#include <stddef.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
int xv_utf8_filter(XEvent *event);
int xv_utf8_lookup(XKeyEvent *event, char **buffer, size_t *capacity,
                   KeySym *keysym, XComposeStatus *compose);
void xv_utf8_window_destroy(Display *dpy, Window win);
void xv_utf8_display_destroy(Display *dpy);
#endif
