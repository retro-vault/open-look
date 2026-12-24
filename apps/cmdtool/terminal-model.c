/* libvterm supplies parsing, terminal state and keyboard encoding. This module
 * owns scrollback and exposes visible cells without depending on XView. */
#include "terminal-model.h"
#include <stdio.h>
#include <string.h>

static int
damage(VTermRect rect, void *user)
{
    TerminalModel *m = user;
    m->dirty = 1;
    if (m->restore_damage) {
        m->restore_damage = 0;
        return 1;
    }
    if (m->writing && m->extras) {
        if (m->pen.grapheme[0]) {
            m->anchor = (VTermPos){rect.start_row, rect.start_col};
            m->anchor_valid = 1;
        }
        for (int row = rect.start_row; row < rect.end_row && row < m->rows; row++)
            for (int col = rect.start_col; col < rect.end_col && col < m->columns; col++)
                if (row >= 0 && col >= 0)
                    m->extras[row * m->columns + col] = m->pen;
    }
    return 1;
}

static int
cursor(VTermPos pos, VTermPos old, int visible, void *user)
{
    TerminalModel *m = user;
    (void)old;
    m->cursor = pos;
    m->cursor_visible = visible;
    m->dirty = 1;
    return 1;
}

static int
property(VTermProp prop, VTermValue *value, void *user)
{
    TerminalModel *m = user;
    if (prop == VTERM_PROP_CURSORVISIBLE)
        m->cursor_visible = value->boolean;
    if (prop == VTERM_PROP_ALTSCREEN) {
        int entering = value->boolean && !m->alternate;
        int leaving = !value->boolean && m->alternate;
        if (entering) {
            free(m->primary_extras);
            size_t size = (size_t)m->rows * m->columns * sizeof(*m->extras);
            m->primary_extras = malloc(size);
            if (m->primary_extras) memcpy(m->primary_extras, m->extras, size);
            m->primary_rows = m->rows; m->primary_columns = m->columns;
            m->primary_images = m->images; m->images = NULL;
        }
        m->offset = 0;
        if (m->extras) memset(m->extras, 0,
            (size_t)m->rows * m->columns * sizeof(*m->extras));
        if (leaving) {
            terminal_images_clear(m);
            m->images = m->primary_images; m->primary_images = NULL;
            if (m->primary_extras) {
                for (int row = 0; row < m->rows && row < m->primary_rows; row++)
                    memcpy(m->extras + row * m->columns,
                        m->primary_extras + row * m->primary_columns,
                        (size_t)(m->columns < m->primary_columns ? m->columns :
                         m->primary_columns) * sizeof(*m->extras));
                free(m->primary_extras); m->primary_extras = NULL;
            }
        }
        m->alternate = value->boolean;
        m->restore_damage = 1;
    }
    if (prop == VTERM_PROP_REVERSE) m->reverse = value->boolean;
    if (prop == VTERM_PROP_MOUSE)
        m->mouse = value->number;
#if TERMINAL_VTERM_0_2
    if (prop == VTERM_PROP_TITLE) {
        /* libvterm 0.2 and later deliver strings in unterminated fragments. */
        size_t used = value->string.initial ? 0 : strlen(m->title);
        snprintf(m->title + used, sizeof(m->title) - used, "%.*s",
            (int)value->string.len, value->string.str ? value->string.str : "");
    }
#else
    if (prop == VTERM_PROP_TITLE && value->string)
        snprintf(m->title, sizeof(m->title), "%s", value->string);
#endif
    m->dirty = 1;
    return 1;
}

#if TERMINAL_VTERM_0_2
/*
 * Since 0.2, libvterm rebuilds its buffers itself. It pushes rows off the top
 * or pops history rows back above the screen, without move callbacks, and only
 * then reports the new size. Apply the same shift to our per-cell attributes.
 */
static int
resize(int rows, int cols, void *user)
{
    TerminalModel *m = user;
    int alternate = m->alternate && m->primary_extras;
    int pushed = m->push_row, popped = m->restored_count;
    TerminalExtra *extras = calloc((size_t)rows * cols, sizeof(*extras));
    TerminalExtra *primary = alternate ?
        calloc((size_t)rows * cols, sizeof(*primary)) : extras;
    if (!extras || !primary) {
        free(extras);
        if (alternate) free(primary);
        return 0;
    }
    TerminalExtra *old = alternate ? m->primary_extras : m->extras;
    int old_rows = alternate ? m->primary_rows : m->rows;
    int old_cols = alternate ? m->primary_columns : m->columns;
    for (int row = 0; row < popped && row < rows; row++) {
        TerminalLine *line = &m->restored[popped - 1 - row];
        memcpy(primary + row * cols, line->extras,
            (size_t)(cols < line->columns ? cols : line->columns) *
            sizeof(*primary));
    }
    for (int row = pushed; old && row < old_rows; row++) {
        int to = row - pushed + popped;
        if (to >= rows) break;
        memcpy(primary + to * cols, old + row * old_cols,
            (size_t)(cols < old_cols ? cols : old_cols) * sizeof(*primary));
    }
    if (alternate) {
        /* Full-screen programs repaint after a resize; keep the top left. */
        for (int row = 0; m->extras && row < rows && row < m->rows; row++)
            memcpy(extras + row * cols, m->extras + row * m->columns,
                (size_t)(cols < m->columns ? cols : m->columns) *
                sizeof(*extras));
        free(m->primary_extras);
        m->primary_extras = primary;
        m->primary_rows = rows;
        m->primary_columns = cols;
    }
    for (TerminalImage *image = alternate ? m->primary_images : m->images;
         image; image = image->next)
        image->row += popped - pushed;
    free(m->extras);
    m->extras = extras;
    m->rows = rows;
    m->columns = cols;
    m->dirty = 1;
    return 1;
}
#else
static int
resize(int rows, int cols, void *user)
{
    TerminalModel *m = user;
    TerminalExtra *extras = calloc((size_t)rows * cols, sizeof(*extras));
    if (!extras) return 0;
    if (m->extras) {
        for (int row = 0; row < rows && row < m->rows; row++)
            memcpy(extras + row * cols, m->extras + row * m->columns,
                (size_t)(cols < m->columns ? cols : m->columns) * sizeof(*extras));
    }
    free(m->extras);
    m->extras = extras;
    m->rows = rows;
    m->columns = cols;
    m->dirty = 1;
    return 1;
}
#endif

static int
move_rect(VTermRect dest, VTermRect source, void *user)
{
    TerminalModel *m = user;
    int rows = dest.end_row - dest.start_row;
    int cols = dest.end_col - dest.start_col;
    if (dest.start_col < 0 || source.start_col < 0 ||
        dest.end_col > m->columns || source.end_col > m->columns)
        return 0;
    for (int i = 0; i < rows; i++) {
        int offset = dest.start_row <= source.start_row ? i : rows - 1 - i;
        int to = dest.start_row + offset, from = source.start_row + offset;
        if (to >= 0 && from >= 0 && to < m->rows && from < m->rows)
            memmove(m->extras + to * m->columns + dest.start_col,
                m->extras + from * m->columns + source.start_col,
                (size_t)cols * sizeof(*m->extras));
    }
    /* Growing the screen pops a history line, then moves existing rows down. */
    if (m->popped_extras && dest.start_row == 1 && source.start_row == 0) {
        memset(m->extras, 0, (size_t)m->columns * sizeof(*m->extras));
        memcpy(m->extras, m->popped_extras,
            (size_t)(m->columns < m->popped_columns ? m->columns :
                     m->popped_columns) * sizeof(*m->extras));
        free(m->popped_extras); m->popped_extras = NULL;
    }
    for (TerminalImage *image = m->images; image; image = image->next)
        if (image->row < source.end_row)
            image->row += dest.start_row - source.start_row;
    m->dirty = 1;
    return 1;
}

static void
blank(TerminalModel *m, VTermScreenCell *cell)
{
    memset(cell, 0, sizeof(*cell));
    cell->width = 1;
    vterm_state_get_default_colors(vterm_obtain_state(m->vt), &cell->fg,
                                  &cell->bg);
}

static int
pushline(int cols, const VTermScreenCell *cells, void *user)
{
    TerminalModel *m = user;
    VTermScreenCell *copy = malloc((size_t)cols * sizeof(*copy));
    TerminalExtra *extras = calloc((size_t)cols, sizeof(*extras));
    if (!copy || !extras) {
        free(copy); free(extras);
        return 0;
    }
    memcpy(copy, cells, (size_t)cols * sizeof(*copy));
    /* A resize can push primary rows while the alternate screen is shown. */
    int hidden = m->alternate && m->primary_extras;
    const TerminalExtra *source = hidden ? m->primary_extras : m->extras;
    int rows = hidden ? m->primary_rows : m->rows;
    int columns = hidden ? m->primary_columns : m->columns;
    if (m->push_row < rows && source)
        memcpy(extras, source + m->push_row * columns,
            (size_t)(cols < columns ? cols : columns) * sizeof(*extras));
    m->push_row++;
    int index = (m->first + m->count) % TERM_HISTORY;
    if (m->count == TERM_HISTORY) {
        free(m->history[index].cells);
        free(m->history[index].extras);
        m->first = (m->first + 1) % TERM_HISTORY;
    } else {
        m->count++;
    }
    m->history[index] = (TerminalLine){cols, copy, extras};
    if (m->offset && m->offset < m->count)
        m->offset++;
    m->dirty = 1;
    return 1;
}

static int
popline(int cols, VTermScreenCell *cells, void *user)
{
    TerminalModel *m = user;
    if (!m->count)
        return 0;
#if TERMINAL_VTERM_0_2
    TerminalLine *restored = realloc(m->restored,
        (size_t)(m->restored_count + 1) * sizeof(*restored));
    if (!restored)
        return 0;
    m->restored = restored;
#else
    int rows, columns;
    vterm_get_size(m->vt, &rows, &columns);
    if ((rows != m->rows || columns != m->columns) && !resize(rows, columns, m))
        return 0;
#endif
    int index = (m->first + --m->count) % TERM_HISTORY;
    TerminalLine *line = &m->history[index];
    for (int col = 0; col < cols; col++) {
        if (col < line->columns)
            cells[col] = line->cells[col];
        else
            blank(m, &cells[col]);
    }
    free(line->cells);
#if TERMINAL_VTERM_0_2
    restored[m->restored_count++] = (TerminalLine){line->columns, NULL,
                                                   line->extras};
#else
    free(m->popped_extras);
    m->popped_extras = line->extras;
    m->popped_columns = line->columns;
#endif
    *line = (TerminalLine){0};
    if (m->offset > m->count)
        m->offset = m->count;
    return 1;
}

int
terminal_model_init(TerminalModel *m, int rows, int cols,
                    VTermOutputCallback *output, void *user)
{
    static const VTermScreenCallbacks callbacks = {
        .damage = damage, .moverect = move_rect, .movecursor = cursor,
        .settermprop = property,
        .resize = resize, .sb_pushline = pushline, .sb_popline = popline
    };
    m->vt = vterm_new(rows, cols);
    if (!m->vt)
        return 0;
    m->rows = rows;
    m->columns = cols;
    m->extras = calloc((size_t)rows * cols, sizeof(*m->extras));
    if (!m->extras) { vterm_free(m->vt); m->vt = NULL; return 0; }
    m->output = output;
    m->output_user = user;
    vterm_set_utf8(m->vt, 1);
    vterm_output_set_callback(m->vt, output, user);
    m->screen = vterm_obtain_screen(m->vt);
    if (!m->screen) {
        vterm_free(m->vt);
        free(m->extras);
        m->extras = NULL;
        m->vt = NULL;
        return 0;
    }
    vterm_screen_set_callbacks(m->screen, &callbacks, m);
    vterm_screen_enable_altscreen(m->screen, 1);
    vterm_screen_set_damage_merge(m->screen, VTERM_DAMAGE_CELL);
    vterm_screen_reset(m->screen, 1);
    return 1;
}

void
terminal_model_clear_history(TerminalModel *m)
{
    for (int i = 0; i < TERM_HISTORY; i++) {
        free(m->history[i].cells);
        free(m->history[i].extras);
        m->history[i] = (TerminalLine){0};
    }
    m->count = m->offset = m->first = 0;
    m->dirty = 1;
}

void
terminal_model_destroy(TerminalModel *m)
{
    terminal_model_clear_history(m);
    if (m->vt)
        vterm_free(m->vt);
    m->vt = NULL;
    free(m->extras);
    free(m->primary_extras);
    free(m->popped_extras);
    free(m->sequence);
    free(m->kitty_data);
    free(m->kitty_header);
    for (unsigned int i = 0; i < m->link_count; i++) free(m->links[i]);
    terminal_images_clear(m);
    m->images = m->primary_images;
    terminal_images_clear(m);
}

void
terminal_model_feed(TerminalModel *m, const char *data, size_t length)
{
    terminal_extended_feed(m, data, length);
}

void
terminal_model_resize(TerminalModel *m, int rows, int columns)
{
    m->writing = 0;
    m->push_row = 0;
    vterm_set_size(m->vt, rows, columns);
    vterm_screen_flush_damage(m->screen);
    while (m->restored_count)
        free(m->restored[--m->restored_count].extras);
    free(m->restored);
    m->restored = NULL;
    m->push_row = 0;
    m->anchor_valid = 0;
}

void
terminal_engine_feed(TerminalModel *m, const char *data, size_t length)
{
    m->push_row = 0;
    vterm_input_write(m->vt, data, length);
    vterm_screen_flush_damage(m->screen);
}

const TerminalExtra *
terminal_model_extra(TerminalModel *m, int row, int col)
{
    static const TerminalExtra empty;
    if (row < 0 || row >= m->rows || col < 0 || col >= m->columns) return &empty;
    int history_row = m->count - m->offset + row;
    if (history_row < m->count) {
        TerminalLine *line = &m->history[(m->first + history_row) % TERM_HISTORY];
        return col < line->columns ? &line->extras[col] : &empty;
    }
    return &m->extras[(row - m->offset) * m->columns + col];
}

void
terminal_model_cell(TerminalModel *m, int row, int col, VTermScreenCell *cell)
{
    blank(m, cell);
    if (row < 0 || col < 0 || col >= m->columns)
        return;
    int history_row = m->count - m->offset + row;
    if (history_row < m->count) {
        TerminalLine *line = &m->history[(m->first + history_row) % TERM_HISTORY];
        if (col < line->columns)
            *cell = line->cells[col];
    } else {
        VTermPos pos = {row - m->offset, col};
        if (pos.row < m->rows)
            vterm_screen_get_cell(m->screen, pos, cell);
    }
}

void
terminal_model_scroll(TerminalModel *m, int lines)
{
    if (m->alternate)
        return;
    m->offset += lines;
    if (m->offset < 0) m->offset = 0;
    if (m->offset > m->count) m->offset = m->count;
    m->dirty = 1;
}
