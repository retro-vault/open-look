/* Restore saved applications once per X session, including direct WM starts. */
#ifndef OLWM_SESSION_H
#define OLWM_SESSION_H

#include <X11/Xlib.h>

/* Borrow dpy after screen initialization. Start ~/.xtoolplaces asynchronously
 * if present, retaining a root-window marker across window-manager restarts.
 * Missing layouts are harmless; other startup failures are logged to stderr.
 */
void session_restore_layout(Display *dpy);

#endif
