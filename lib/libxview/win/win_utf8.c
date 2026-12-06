/* Xlib input methods and Compose support without changing Event or Window.
 * Contexts are destroyed with their windows, before their display closes.
 */
#include "win_utf8.h"
#include "../../olgx/ol_utf8.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct input_display {
    Display *dpy;
    XIM im;
    struct input_display *next;
} Input_display;
typedef struct input_window {
    Display *dpy;
    Window win;
    XIC ic;
    struct input_window *next;
} Input_window;
static Input_display *displays;
static Input_window *windows;

static void
input_method_destroyed(XIM im, XPointer client, XPointer call)
{
    Input_display *display = (Input_display *)client;
    Input_window *window;
    (void)im;
    (void)call;
    display->im = NULL;
    /* Xlib destroys the associated ICs with the IM. Do not destroy them a
     * second time when windows close or the input-method server disappears. */
    for (window = windows; window; window = window->next)
        if (window->dpy == display->dpy) window->ic = NULL;
}

static XIC
input_context(Display *dpy, Window win)
{
    Input_display *display;
    Input_window *window;
    for (window = windows; window; window = window->next)
        if (window->dpy == dpy && window->win == win) return window->ic;
    for (display = displays; display; display = display->next)
        if (display->dpy == dpy) break;
    if (!display) {
        display = calloc(1, sizeof(*display));
        if (!display) return NULL;
        display->dpy = dpy;
        XSetLocaleModifiers("");
        display->im = XOpenIM(dpy, NULL, NULL, NULL);
        /* Compose remains available without an external input-method server. */
        if (!display->im) {
            XSetLocaleModifiers("@im=none");
            display->im = XOpenIM(dpy, NULL, NULL, NULL);
        }
        if (display->im) {
            XIMCallback callback;
            callback.client_data = (XPointer)display;
            callback.callback = input_method_destroyed;
            XSetIMValues(display->im, XNDestroyCallback, &callback, NULL);
        }
        display->next = displays;
        displays = display;
    }
    if (!display->im) return NULL;
    window = calloc(1, sizeof(*window));
    if (!window) return NULL;
    window->dpy = dpy;
    window->win = win;
    window->ic = XCreateIC(display->im,
        XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
        XNClientWindow, win, XNFocusWindow, win, NULL);
    window->next = windows;
    windows = window;
    return window->ic;
}

int
xv_utf8_filter(XEvent *event)
{
    XIC ic;
    if (!ol_utf8_enabled()) return 0;
    if (event->type == KeyPress || event->type == FocusIn ||
        event->type == FocusOut) {
        ic = input_context(event->xany.display, event->xany.window);
        if (ic) {
            if (event->type == FocusOut) XUnsetICFocus(ic);
            else XSetICFocus(ic);
        }
    }
    return XFilterEvent(event, None);
}

int
xv_utf8_lookup(XKeyEvent *event, char **buffer, size_t *capacity,
                KeySym *keysym, XComposeStatus *compose)
{
    XIC ic = input_context(event->display, event->window);
    Status status;
    int len;
    *keysym = NoSymbol;
    (*buffer)[0] = 0;
    if (ic && event->type == KeyPress) {
        len = Xutf8LookupString(ic, event, *buffer, (int)*capacity - 1,
                               keysym, &status);
        if (status == XBufferOverflow) {
            char *larger;
            if (len < 0 || len == INT_MAX) return 0;
            larger = realloc(*buffer, (size_t)len + 1);
            if (!larger) return 0;
            *buffer = larger;
            *capacity = (size_t)len + 1;
            len = Xutf8LookupString(ic, event, *buffer, len, keysym, &status);
        }
        if (status != XLookupChars && status != XLookupBoth) len = 0;
        if (len < 0 || !ol_utf8_valid(*buffer, (size_t)len)) len = 0;
    } else {
        /* XLookupString returns Latin-1; never pass its high bytes as UTF-8.
         * KeyRelease is keysym-only: Xutf8LookupString requires KeyPress. */
        char latin[64];
        int i, n = XLookupString(event, latin, sizeof(latin), keysym, compose);
        len = 0;
        if (event->type == KeyPress) {
            for (i = 0; i < n && (size_t)len + 2 < *capacity; i++) {
                unsigned char c = (unsigned char)latin[i];
                if (c >= 128) (*buffer)[len++] = (char)(0xc0 | (c >> 6));
                (*buffer)[len++] = (char)(c < 128 ? c : 0x80 | (c & 63));
            }
        }
    }
    (*buffer)[len] = 0;
    return len;
}

void
xv_utf8_window_destroy(Display *dpy, Window win)
{
    Input_window **link = &windows, *entry;
    while ((entry = *link)) {
        if (entry->dpy != dpy || (win && entry->win != win)) {
            link = &entry->next;
            continue;
        }
        *link = entry->next;
        if (entry->ic) XDestroyIC(entry->ic);
        free(entry);
    }
}

void
xv_utf8_display_destroy(Display *dpy)
{
    Input_display **link = &displays, *entry;
    xv_utf8_window_destroy(dpy, None);
    while ((entry = *link)) {
        if (entry->dpy != dpy) { link = &entry->next; continue; }
        *link = entry->next;
        if (entry->im) XCloseIM(entry->im);
        free(entry);
    }
}
