/* Run xtoolplaces' shell script once per X session, never on WM re-exec. */
#include "session.h"

#include <X11/Xatom.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

void
session_restore_layout(Display *dpy)
{
    Atom marker = XInternAtom(dpy, "_OPENLOOK_LAYOUT_RESTORED", False);
    Atom actual_type;
    int actual_format;
    unsigned long count, remaining;
    unsigned char *data = NULL;
    unsigned long restored = 1;
    Window root = DefaultRootWindow(dpy);
    const char *home;
    char *path;
    struct stat info;
    pid_t pid;

    if (XGetWindowProperty(dpy, root, marker, 0, 0, False, AnyPropertyType,
                           &actual_type, &actual_format, &count, &remaining,
                           &data) != Success)
        return;
    if (data != NULL)
        XFree(data);
    if (actual_type != None)
        return;

    /* Mark even an empty session: saving later must not cause Restart WM to
     * launch duplicates. X server reset removes this marker for next login.
     */
    XChangeProperty(dpy, root, marker, XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char *)&restored, 1);
    XSync(dpy, False);

    home = getenv("HOME");
    if (home == NULL || home[0] == '\0')
        return;
    path = malloc(strlen(home) + sizeof("/.xtoolplaces"));
    if (path == NULL) {
        perror("olwm: allocate saved layout path");
        return;
    }
    sprintf(path, "%s/.xtoolplaces", home);
    if (stat(path, &info) < 0) {
        if (errno != ENOENT)
            perror("olwm: saved layout");
        free(path);
        return;
    }
    if (!S_ISREG(info.st_mode)) {
        fprintf(stderr, "olwm: saved layout is not a regular file: %s\n", path);
        free(path);
        return;
    }

    pid = fork();
    if (pid == 0) {
        close(ConnectionNumber(dpy));
        if (chdir(home) < 0) {
            perror("olwm: saved layout home directory");
            _exit(1);
        }
        execl("/bin/sh", "sh", path, (char *)NULL);
        perror("olwm: restore saved layout");
        _exit(1);
    }
    if (pid < 0)
        perror("olwm: fork for saved layout");
    free(path);
}
