/* Toolkit-independent terminal screen and bounded scrollback owned by cmdtool. */
#ifndef OPENLOOK_TERMINAL_MODEL_H
#define OPENLOOK_TERMINAL_MODEL_H
#include <vterm.h>

/* libvterm 0.2 changed string properties and rebuilds its buffers on resize. */
#define TERMINAL_VTERM_0_2 (VTERM_VERSION_MAJOR > 0 || VTERM_VERSION_MINOR >= 2)

enum { TERM_HISTORY = 10000 };
typedef struct {
    unsigned char dim, overline, underline, underline_color;
    VTermColor line_color;
    unsigned short link;
    char grapheme[96];
} TerminalExtra;
typedef struct {
    int columns;
    VTermScreenCell *cells;
    TerminalExtra *extras;
} TerminalLine;
typedef struct TerminalImage {
    struct TerminalImage *next;
    unsigned char *rgba;
    int width, height, columns, rows, row, col, hidden;
    unsigned int id;
} TerminalImage;
typedef struct {
    VTerm *vt;
    VTermScreen *screen;
    int rows, columns, dirty, cursor_visible, alternate, mouse, reverse;
    VTermPos cursor;
    TerminalLine history[TERM_HISTORY];
    int first, count, offset;
    char title[256];
    TerminalExtra *extras, *primary_extras, *popped_extras, pen, saved_pen;
    int popped_columns;
    TerminalLine *restored; /* history rows popped during the current resize */
    int restored_count;
    int primary_rows, primary_columns, restore_damage;
    char *links[1024];
    unsigned int link_count;
    int writing, push_row, join_next, regional, anchor_valid;
    VTermPos anchor;
    unsigned char utf8[4];
    int utf8_length;
    char *sequence;
    size_t sequence_length, sequence_capacity;
    int parser, string_escape, discarded;
    VTermOutputCallback *output;
    void *output_user;
    TerminalImage *images, *primary_images;
    char *kitty_data, *kitty_header;
    size_t kitty_length;
} TerminalModel;

/* Initialize a zeroed model; output and user are borrowed until destroy.
 * Return zero on allocation failure. */
int terminal_model_init(TerminalModel *model, int rows, int columns,
                        VTermOutputCallback *output, void *user);
/* Release the model's terminal and scrollback allocations. */
void terminal_model_destroy(TerminalModel *model);
/* Feed output bytes, including partial UTF-8/escape sequences. */
void terminal_model_feed(TerminalModel *model, const char *data, size_t length);
/* Resize the screen, preserving visual attributes of restored history lines. */
void terminal_model_resize(TerminalModel *model, int rows, int columns);
/* Read a viewport cell, including scrollback; blank-pad old narrow lines. */
void terminal_model_cell(TerminalModel *model, int row, int col,
                         VTermScreenCell *cell);
/* Scroll by lines, positive toward older output; ignored on alternate screen. */
void terminal_model_scroll(TerminalModel *model, int lines);
/* Drop scrollback without altering the current terminal screen. */
void terminal_model_clear_history(TerminalModel *model);
/* Read visual attributes for a viewport cell; result is borrowed until input. */
const TerminalExtra *terminal_model_extra(TerminalModel *model, int row, int col);
/* Internal extension parser: streaming UTF-8, SGR styles, links and images. */
void terminal_extended_feed(TerminalModel *model, const char *data, size_t length);
/* Decode a completed DCS/APC image sequence with bounded allocations. */
void terminal_image_sequence(TerminalModel *model, const char *sequence, size_t length);
/* Release all inline images. */
void terminal_images_clear(TerminalModel *model);
/* Feed a complete ordinary token to libvterm and deliver its damage callbacks. */
void terminal_engine_feed(TerminalModel *model, const char *data, size_t length);
#endif
