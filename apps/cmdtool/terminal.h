/* Private cmdtool UI and PTY ownership; public XView tty APIs stay unchanged. */
#ifndef OPENLOOK_TERMINAL_H
#define OPENLOOK_TERMINAL_H
#include "terminal-model.h"
#include <pango/pangocairo.h>
#include <xview/xview.h>
#include <xview/canvas.h>
#include <xview/sel_pkg.h>
#include <sys/types.h>

typedef struct {
    TerminalModel model;
    Frame frame;
    Canvas canvas;
    Xv_window paint;
    Display *display;
    Window window;
    Visual *visual;
    Colormap colormap;
    int depth, width, height, cell_width, cell_height, ascent;
    PangoLayout *layout;
    PangoFontDescription *font;
    cairo_surface_t *surface;
    Pixmap buffer;
    GC gc;
    int pty, closing, selected, selecting, start_row, start_col, end_row, end_col;
    pid_t child;
    char *pending, *selection, *clipboard;
    size_t pending_length, pending_offset;
    Selection_owner primary_owner, clipboard_owner;
    Selection_item primary_item, clipboard_item;
    Atom utf8;
    Menu menu;
} Terminal;

/* Start the modern cmdtool UI and shell; return the application exit status. */
int cmdtool_terminal_main(int argc, char **argv);
/* Initialize/release shaped text drawing resources, all owned by terminal. */
int terminal_draw_init(Terminal *terminal);
void terminal_draw_destroy(Terminal *terminal);
/* Repaint the current viewport. Safe before drawing has been initialized. */
void terminal_draw(Terminal *terminal);
/* Return nonzero when this visible cell is in the active text selection. */
int terminal_selected(Terminal *terminal, int row, int col);
/* Encode user input and handle the native canvas/menu/selection events. */
void terminal_event(Xv_window window, Event *event, Notify_arg arg);
/* Create selection owners and the native right-click menu. */
void terminal_input_init(Terminal *terminal);
/* Queue bytes for the PTY, retaining partial writes under backpressure. */
void terminal_send(const char *data, size_t length, void *user);
/* Resize the model, backing store and shell PTY to the canvas. */
void terminal_resize(Canvas canvas, int width, int height);
#endif
