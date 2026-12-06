/* Native OPEN LOOK terminal front end. Shell editing/history/completion run
 * on a real PTY; libvterm handles emulation, separate from legacy TERMSW. */
#define _GNU_SOURCE
#include "terminal.h"
#include "app-icon.h"
#include <xview/defaults.h>
#include <xview/xv_xrect.h>
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static Terminal terminal;

static Notify_value
write_pending(Notify_client client, int fd)
{
    Terminal *t = (Terminal *)client;
    while (t->pending_offset < t->pending_length) {
        ssize_t written = write(fd, t->pending + t->pending_offset,
                               t->pending_length - t->pending_offset);
        if (written > 0) t->pending_offset += (size_t)written;
        else if (written < 0 && errno == EINTR) continue;
        else if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return NOTIFY_DONE;
        else break;
    }
    notify_set_output_func((Notify_client)t, NOTIFY_FUNC_NULL, fd);
    t->pending_offset = t->pending_length = 0;
    free(t->pending);
    t->pending = NULL;
    return NOTIFY_DONE;
}

void
terminal_send(const char *data, size_t length, void *user)
{
    Terminal *t = user;
    if (t->pty < 0 || t->closing || !length)
        return;
    size_t left = t->pending_length - t->pending_offset;
    if (length > 16 * 1024 * 1024 - left) {
        XBell(t->display, 0);
        return;
    }
    char *pending = malloc(left + length);
    if (!pending) { perror("cmdtool: input queue"); return; }
    if (left) memcpy(pending, t->pending + t->pending_offset, left);
    memcpy(pending + left, data, length);
    free(t->pending);
    t->pending = pending;
    t->pending_offset = 0;
    t->pending_length = left + length;
    notify_set_output_func((Notify_client)t, write_pending, t->pty);
    write_pending((Notify_client)t, t->pty);
}

static Notify_value
read_pty(Notify_client client, int fd)
{
    Terminal *t = (Terminal *)client;
    char buffer[16384];
    /* Bound each dispatch so a continuously-writing child cannot starve UI. */
    for (int i = 0; i < 32; i++) {
        ssize_t count = read(fd, buffer, sizeof(buffer));
        if (count > 0) {
            t->selected = t->selecting = 0;
            terminal_model_feed(&t->model, buffer, (size_t)count);
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        } else {
            notify_set_input_func((Notify_client)t, NOTIFY_FUNC_NULL, fd);
            break;
        }
    }
    if (t->model.dirty) terminal_draw(t);
    return NOTIFY_DONE;
}

static Notify_value
child_exited(Notify_client client, int pid, int *status, struct rusage *usage)
{
    Terminal *t = (Terminal *)client;
    (void)pid;
    (void)usage;
    if (!WIFEXITED(*status) && !WIFSIGNALED(*status))
        return NOTIFY_DONE;
    t->child = 0;
    if (t->closing)
        return NOTIFY_DONE;
    read_pty(client, t->pty);
    xv_destroy_safe(t->frame);
    return NOTIFY_DONE;
}

static Notify_value
destroy(Notify_client client, Destroy_status status)
{
    Terminal *t = &terminal;
    if (status == DESTROY_CLEANUP) {
        t->closing = 1;
        if (t->child > 0) {
            notify_set_wait3_func((Notify_client)t, NOTIFY_FUNC_NULL, t->child);
            kill(-t->child, SIGHUP);
            t->child = 0;
        }
        if (t->pty >= 0) {
            notify_set_input_func((Notify_client)t, NOTIFY_FUNC_NULL, t->pty);
            notify_set_output_func((Notify_client)t, NOTIFY_FUNC_NULL, t->pty);
            close(t->pty);
            t->pty = -1;
        }
        notify_stop();
    }
    return notify_next_destroy_func(client, status);
}

static void
repaint(Canvas canvas, Xv_window paint, Display *display, Window xid,
        Xv_xrectlist *rectangles)
{
    (void)paint; (void)display; (void)xid; (void)rectangles;
    Terminal *t = (Terminal *)xv_get(canvas, WIN_CLIENT_DATA);
    if (t) terminal_draw(t);
}

void
terminal_resize(Canvas canvas, int width, int height)
{
    Terminal *t = (Terminal *)xv_get(canvas, WIN_CLIENT_DATA);
    if (!t || !t->cell_width || width < 1 || height < 1)
        return;
    t->width = width;
    t->height = height;
    int columns = width / t->cell_width;
    int rows = height / t->cell_height;
    if (columns < 1) columns = 1;
    if (rows < 1) rows = 1;
    if (columns > 1000) columns = 1000;
    if (rows > 1000) rows = 1000;
    terminal_model_resize(&t->model, rows, columns);
    if (t->pty >= 0) {
        struct winsize size = {.ws_row = rows, .ws_col = columns};
        if (ioctl(t->pty, TIOCSWINSZ, &size) < 0)
            perror("cmdtool: resize PTY");
    }
    if (t->surface) cairo_surface_destroy(t->surface);
    if (t->buffer) XFreePixmap(t->display, t->buffer);
    t->surface = NULL;
    t->buffer = None;
    t->selected = 0;
    terminal_draw(t);
}

int
cmdtool_terminal_main(int argc, char **argv)
{
    Terminal *t = &terminal;
    t->pty = -1;
    /* Enable the existing XView XIM path for this application only. */
    setenv("OPENLOOK_UTF8", "1", 1);
    setlocale(LC_CTYPE, "");
    if (MB_CUR_MAX == 1) setlocale(LC_CTYPE, "C.UTF-8");
    xv_init(XV_INIT_ARGC_PTR_ARGV, &argc, argv, XV_USE_LOCALE, TRUE, NULL);
    if (MB_CUR_MAX == 1 && !setlocale(LC_CTYPE, "C.UTF-8")) {
        fprintf(stderr, "cmdtool: a UTF-8 locale is required\n");
        return 1;
    }
    char *initial = NULL;
    int login = 0, index = 1;
    while (index < argc) {
        if (!strcmp(argv[index], "--")) { index++; break; }
        if (!strcmp(argv[index], "-e")) { index++; break; }
        if (!strcmp(argv[index], "-I") && index + 1 < argc) {
            initial = argv[index + 1]; index += 2; continue;
        }
        if (!strcmp(argv[index], "-L")) { login = 1; index++; continue; }
        if (argv[index][0] != '-') break;
        fprintf(stderr, "Usage: cmdtool [XView options] [-L] [-I command] "
                        "[-e program args...]\n"
                        "Use cmdtool --legacy for editable transcript mode.\n");
        return !strcmp(argv[index], "--help") ? 0 : 1;
    }
    char *shell_args[2] = {getenv("SHELL"), NULL};
    if (!shell_args[0] || !shell_args[0][0])
        shell_args[0] = access("/bin/bash", X_OK) == 0 ? "/bin/bash" : "/bin/sh";
    char **command = index < argc ? argv + index : shell_args;
    if (!terminal_model_init(&t->model, 24, 80, terminal_send, t)) return 1;
    t->frame = xv_create(NULL, FRAME, FRAME_LABEL, "cmdtool",
        FRAME_NO_CONFIRM, TRUE, FRAME_SHOW_FOOTER, TRUE,
        FRAME_MIN_SIZE, 80, 60, XV_SHOW, FALSE, NULL);
    xv_set(t->frame, FRAME_WM_COMMAND_ARGC_ARGV, argc - 1, argv + 1, NULL);
    app_icon_apply(xv_get(t->frame, FRAME_ICON), "terminal");
    xv_set(xv_get(t->frame, FRAME_ICON), ICON_LABEL, "Cmdtool", NULL);
    t->display = (Display *)xv_get(t->frame, XV_DISPLAY);
    t->canvas = xv_create(t->frame, CANVAS, CANVAS_X_PAINT_WINDOW, TRUE,
        OPENWIN_SHOW_BORDERS, FALSE, CANVAS_RETAINED, FALSE,
        CANVAS_AUTO_EXPAND, TRUE, CANVAS_AUTO_SHRINK, TRUE,
        WIN_CLIENT_DATA, t, CANVAS_REPAINT_PROC, repaint,
        CANVAS_RESIZE_PROC, terminal_resize, XV_X, 0, XV_Y, 0, NULL);
    t->paint = canvas_paint_window(t->canvas);
    t->window = (Window)xv_get(t->paint, XV_XID);
    if (!terminal_draw_init(t)) {
        fprintf(stderr, "cmdtool: cannot load terminal font\n");
        return 1;
    }
    int columns = defaults_get_integer_check("window.columns", "Window.Columns",
                                             80, 1, 1000);
    int rows = defaults_get_integer_check("window.rows", "Window.Rows", 24, 1, 1000);
    if (!defaults_exists("window.width", "Window.Width") &&
        !defaults_exists("window.height", "Window.Height") &&
        !defaults_exists("window.geometry", "Window.Geometry")) {
        xv_set(t->canvas, XV_WIDTH, columns * t->cell_width,
               XV_HEIGHT, rows * t->cell_height, NULL);
        window_fit(t->frame);
    }
    terminal_input_init(t);
    terminal_resize(t->canvas, (int)xv_get(t->paint, XV_WIDTH),
                    (int)xv_get(t->paint, XV_HEIGHT));
    struct winsize size = {.ws_row = t->model.rows, .ws_col = t->model.columns};
    t->child = forkpty(&t->pty, NULL, NULL, &size);
    if (t->child < 0) { perror("cmdtool: forkpty"); return 1; }
    if (t->child == 0) {
        close(ConnectionNumber(t->display));
        setenv("TERM", "xterm-256color", 1);
        setenv("COLORTERM", "truecolor", 1);
        setenv("TERM_PROGRAM", "OpenLook Cmdtool", 1);
        setenv("TERM_PROGRAM_VERSION", "1.0", 1);
        unsetenv("TERMCAP");
        /* A UTF-8 terminal needs a matching character locale in its child. */
        {
            const char *all = getenv("LC_ALL");
            if (all && *all) {
                const char *categories[] = {"LC_TIME", "LC_NUMERIC", "LC_MONETARY",
                    "LC_MESSAGES", "LC_COLLATE"};
                for (size_t i = 0; i < sizeof(categories)/sizeof(categories[0]); i++)
                    setenv(categories[i], all, 1);
                unsetenv("LC_ALL");
            }
            setenv("LC_CTYPE", setlocale(LC_CTYPE, NULL), 1);
        }
        signal(SIGPIPE, SIG_DFL);
        signal(SIGCHLD, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        char *program = command[0];
        if (login) {
            const char *base = strrchr(program, '/');
            char *name = malloc(strlen(base ? base + 1 : program) + 2);
            if (!name) _exit(127);
            sprintf(name, "-%s", base ? base + 1 : program);
            command[0] = name;
        }
        execvp(program, command);
        perror("cmdtool: exec");
        _exit(127);
    }
    fcntl(t->pty, F_SETFD, FD_CLOEXEC);
    int flags = fcntl(t->pty, F_GETFL);
    if (flags < 0 || fcntl(t->pty, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("cmdtool: nonblocking PTY");
        kill(-t->child, SIGHUP);
        return 1;
    }
    notify_set_input_func((Notify_client)t, read_pty, t->pty);
    notify_set_wait3_func((Notify_client)t, child_exited, t->child);
    notify_interpose_destroy_func(t->frame, destroy);
    if (initial) {
        terminal_send(initial, strlen(initial), t);
        terminal_send("\n", 1, t);
    }
    /* xv_main_loop maps the frame after draining queued X events. Mapping it
     * here lets an immediate WM close destroy it during that initial drain,
     * before the main loop starts, leaving a destroyed frame in the loop. */
    xv_set(t->paint, WIN_SET_FOCUS, NULL);
    xv_main_loop(t->frame);
    terminal_draw_destroy(t);
    terminal_model_destroy(&t->model);
    free(t->pending);
    free(t->selection);
    free(t->clipboard);
    return 0;
}
