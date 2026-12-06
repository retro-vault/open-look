/* Native selection/menu handling and libvterm key/mouse encoding. */
#include "terminal.h"
#include <X11/keysym.h>
#include <string.h>
#include <wchar.h>
#include <unistd.h>
#include <sys/resource.h>

static VTermModifier
modifiers(unsigned int state)
{
    return ((state & ShiftMask) ? VTERM_MOD_SHIFT : 0) |
           ((state & ControlMask) ? VTERM_MOD_CTRL : 0) |
           ((state & Mod1Mask) ? VTERM_MOD_ALT : 0);
}

int
terminal_selected(Terminal *t, int row, int col)
{
    if (!t->selected) return 0;
    int first = t->start_row * t->model.columns + t->start_col;
    int last = t->end_row * t->model.columns + t->end_col;
    if (first > last) { int swap = first; first = last; last = swap; }
    int position = row * t->model.columns + col;
    return position >= first && position <= last;
}

static size_t
utf8(uint32_t c, char *s)
{
    if (c < 0x80) { s[0] = c; return 1; }
    if (c < 0x800) { s[0] = 0xc0 | (c >> 6); s[1] = 0x80 | (c & 63); return 2; }
    if (c < 0x10000) {
        s[0] = 0xe0 | (c >> 12); s[1] = 0x80 | ((c >> 6) & 63);
        s[2] = 0x80 | (c & 63); return 3;
    }
    s[0] = 0xf0 | (c >> 18); s[1] = 0x80 | ((c >> 12) & 63);
    s[2] = 0x80 | ((c >> 6) & 63); s[3] = 0x80 | (c & 63); return 4;
}

static void
select_text(Terminal *t)
{
    size_t capacity = (size_t)t->model.rows * t->model.columns *
        (sizeof(((TerminalExtra *)0)->grapheme) + 1) + 1;
    char *text = malloc(capacity);
    if (!text) return;
    size_t length = 0;
    for (int row = 0; row < t->model.rows; row++) {
        size_t start = length, end = length;
        int touched = 0;
        for (int col = 0; col < t->model.columns; col++) {
            if (!terminal_selected(t, row, col)) continue;
            touched = 1;
            VTermScreenCell cell;
            terminal_model_cell(&t->model, row, col, &cell);
            if (cell.chars[0] == (uint32_t)-1) continue;
            const TerminalExtra *extra = terminal_model_extra(&t->model, row, col);
            if (extra->grapheme[0]) {
                size_t size = strlen(extra->grapheme);
                memcpy(text + length, extra->grapheme, size);
                length += size; end = length;
            } else if (!cell.chars[0]) text[length++] = ' ';
            else {
                for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell.chars[i]; i++)
                    length += utf8(cell.chars[i], text + length);
                if (cell.chars[0] != ' ') end = length;
            }
        }
        if (touched) {
            length = end > start ? end : start;
            text[length++] = '\n';
        }
    }
    if (length) length--;
    text[length] = 0;
    xv_set(t->primary_owner, SEL_OWN, FALSE, NULL);
    free(t->selection);
    t->selection = text;
    xv_set(t->primary_item, SEL_DATA, text, SEL_LENGTH, (long)length, NULL);
    xv_set(t->primary_owner, SEL_OWN, TRUE, NULL);
}

static void
copy(Terminal *t)
{
    if (!t->selection) return;
    size_t length = strlen(t->selection);
    char *text = malloc(length + 1);
    if (!text) return;
    memcpy(text, t->selection, length + 1);
    xv_set(t->clipboard_owner, SEL_OWN, FALSE, NULL);
    free(t->clipboard);
    t->clipboard = text;
    xv_set(t->clipboard_item, SEL_DATA, text, SEL_LENGTH, (long)length, NULL);
    xv_set(t->clipboard_owner, SEL_OWN, TRUE, NULL);
}

static void
paste(Terminal *t, const char *rank)
{
    Selection_requestor request = xv_create(t->paint, SELECTION_REQUESTOR,
        SEL_RANK_NAME, rank, SEL_TYPE_NAME, "UTF8_STRING", NULL);
    unsigned long length = 0;
    int format = 0;
    char *data = (char *)xv_get(request, SEL_DATA, &length, &format);
    if (data && length != (unsigned long)SEL_ERROR && format == 8 && length <= 4 * 1024 * 1024) {
        t->model.offset = 0;
        vterm_keyboard_start_paste(t->model.vt);
        /* Remove ESC and other control characters that could end bracketed
         * paste or inject commands. Preserve tabs and normalize line endings. */
        size_t used = 0;
        for (unsigned long i = 0; i < length; i++) {
            unsigned char c = data[i];
            if (c == '\n') c = '\r';
            if (c >= 32 || c == '\r' || c == '\t')
                data[used++] = c;
        }
        terminal_send(data, used, t);
        vterm_keyboard_end_paste(t->model.vt);
    }
    if (data && length != (unsigned long)SEL_ERROR) free(data);
    xv_destroy(request);
}

static Notify_value
browser_exited(Notify_client client, int pid, int *status, struct rusage *usage)
{
    (void)client; (void)pid; (void)status; (void)usage;
    return NOTIFY_DONE;
}

static void
open_link(Terminal *t, unsigned short link)
{
    if (!link || link > t->model.link_count) return;
    const char *url = t->model.links[link - 1];
    if (strncmp(url,"https://",8) && strncmp(url,"http://",7)) return;
    pid_t pid = fork();
    if (pid == 0) {
        close(ConnectionNumber(t->display));
        setsid();
        execlp("mosaix", "mosaix", url, (char *)NULL);
        execlp("xdg-open", "xdg-open", url, (char *)NULL);
        _exit(127);
    }
    if (pid > 0) notify_set_wait3_func((Notify_client)t, browser_exited, pid);
}

static void
menu_action(Menu menu, Menu_item item)
{
    Terminal *t = (Terminal *)xv_get(menu, MENU_CLIENT_DATA);
    switch ((int)xv_get(item, MENU_VALUE)) {
    case 1: copy(t); break;
    case 2: paste(t, "CLIPBOARD"); break;
    case 3: terminal_model_clear_history(&t->model); terminal_draw(t); break;
    }
}

static VTermKey
keycode(KeySym key)
{
    switch (key) {
    case XK_Return: return VTERM_KEY_ENTER;
    case XK_Tab: case XK_ISO_Left_Tab: return VTERM_KEY_TAB;
    case XK_BackSpace: return VTERM_KEY_BACKSPACE;
    case XK_Escape: return VTERM_KEY_ESCAPE;
    case XK_Up: case XK_KP_Up: return VTERM_KEY_UP;
    case XK_Down: case XK_KP_Down: return VTERM_KEY_DOWN;
    case XK_Left: case XK_KP_Left: return VTERM_KEY_LEFT;
    case XK_Right: case XK_KP_Right: return VTERM_KEY_RIGHT;
    case XK_Insert: case XK_KP_Insert: return VTERM_KEY_INS;
    case XK_Delete: case XK_KP_Delete: return VTERM_KEY_DEL;
    case XK_Home: case XK_KP_Home: return VTERM_KEY_HOME;
    case XK_End: case XK_KP_End: return VTERM_KEY_END;
    case XK_Page_Up: case XK_KP_Page_Up: return VTERM_KEY_PAGEUP;
    case XK_Page_Down: case XK_KP_Page_Down: return VTERM_KEY_PAGEDOWN;
    case XK_KP_Enter: return VTERM_KEY_KP_ENTER;
    case XK_KP_Add: return VTERM_KEY_KP_PLUS;
    case XK_KP_Subtract: return VTERM_KEY_KP_MINUS;
    case XK_KP_Multiply: return VTERM_KEY_KP_MULT;
    case XK_KP_Divide: return VTERM_KEY_KP_DIVIDE;
    case XK_KP_Decimal: return VTERM_KEY_KP_PERIOD;
    default:
        if (key >= XK_F1 && key <= XK_F35)
            return VTERM_KEY_FUNCTION(key - XK_F1 + 1);
        if (key >= XK_KP_0 && key <= XK_KP_9)
            return VTERM_KEY_KP_0 + key - XK_KP_0;
        return VTERM_KEY_NONE;
    }
}

static void
keyboard(Terminal *t, Event *event, XKeyEvent *key)
{
    KeySym symbol;
    char fallback[128];
    int length = XLookupString(key, fallback, sizeof(fallback) - 1, &symbol, NULL);
    fallback[length] = 0;
    VTermModifier mod = modifiers(key->state);
    if ((mod & (VTERM_MOD_CTRL | VTERM_MOD_SHIFT)) ==
        (VTERM_MOD_CTRL | VTERM_MOD_SHIFT)) {
        if (symbol == XK_C || symbol == XK_c) { copy(t); return; }
        if (symbol == XK_V || symbol == XK_v) { paste(t, "CLIPBOARD"); return; }
    }
    if (mod == VTERM_MOD_SHIFT) {
        if (symbol == XK_Insert) { paste(t, "PRIMARY"); return; }
        if (symbol == XK_Page_Up || symbol == XK_Page_Down) {
            terminal_model_scroll(&t->model, (t->model.rows - 1) *
                                   (symbol == XK_Page_Up ? 1 : -1));
            t->selected = 0;
            terminal_draw(t);
            return;
        }
    }
    t->model.offset = 0;
    t->selected = 0;
    VTermKey encoded = keycode(symbol);
    if (encoded != VTERM_KEY_NONE)
        vterm_keyboard_key(t->model.vt, encoded, mod);
    else if ((mod & VTERM_MOD_CTRL) && symbol < 128)
        vterm_keyboard_unichar(t->model.vt, symbol, mod);
    else {
        const char *text = event_string(event);
        if (!text) text = fallback;
        mbstate_t state = {0};
        size_t left = strlen(text);
        while (left) {
            wchar_t wc;
            size_t used = mbrtowc(&wc, text, left, &state);
            if (used == (size_t)-1 || used == (size_t)-2 || !used) break;
            vterm_keyboard_unichar(t->model.vt, wc, mod);
            text += used;
            left -= used;
        }
    }
    terminal_draw(t);
}

void
terminal_event(Xv_window window, Event *event, Notify_arg arg)
{
    Terminal *t = (Terminal *)xv_get(window, WIN_CLIENT_DATA);
    XEvent *x = event_xevent(event);
    (void)arg;
    if (!t || !x || t->closing) return;
    if (x->type == KeyPress) { keyboard(t, event, &x->xkey); return; }
    if (x->type == FocusIn) vterm_state_focus_in(vterm_obtain_state(t->model.vt));
    if (x->type == FocusOut) vterm_state_focus_out(vterm_obtain_state(t->model.vt));
    if (x->type != ButtonPress && x->type != ButtonRelease &&
        x->type != MotionNotify) return;
    unsigned int state = x->xbutton.state;
    int row = event_y(event) / t->cell_height;
    int col = event_x(event) / t->cell_width;
    if (row < 0) row = 0;
    if (row >= t->model.rows) row = t->model.rows - 1;
    if (col < 0) col = 0;
    if (col >= t->model.columns) col = t->model.columns - 1;
    const TerminalExtra *extra = terminal_model_extra(&t->model, row, col);
    if (x->type == MotionNotify)
        xv_set(t->frame, FRAME_LEFT_FOOTER,
            extra->link ? t->model.links[extra->link - 1] : "", NULL);
    if (x->type == ButtonPress && x->xbutton.button == 1 &&
        (state & ControlMask) && extra->link) {
        open_link(t, extra->link); return;
    }
    if (t->model.mouse && !(state & ShiftMask)) {
        vterm_mouse_move(t->model.vt, row, col, modifiers(state));
        if (x->type != MotionNotify)
            vterm_mouse_button(t->model.vt, x->xbutton.button,
                                x->type == ButtonPress, modifiers(state));
        return;
    }
    if (x->type == ButtonPress) {
        xv_set(window, WIN_SET_FOCUS, NULL);
        if (x->xbutton.button == 4 || x->xbutton.button == 5) {
            terminal_model_scroll(&t->model, x->xbutton.button == 4 ? 3 : -3);
            t->selected = 0;
        } else if (x->xbutton.button == 2) {
            paste(t, "PRIMARY");
        } else if (x->xbutton.button == 3) {
            menu_show(t->menu, window, event, NULL);
        } else if (x->xbutton.button == 1) {
            t->selected = t->selecting = 1;
            t->start_row = t->end_row = row;
            t->start_col = t->end_col = col;
        }
    } else if (t->selecting) {
        t->end_row = row;
        t->end_col = col;
        if (x->type == ButtonRelease && x->xbutton.button == 1) {
            t->selecting = 0;
            select_text(t);
        }
    }
    terminal_draw(t);
}

void
terminal_input_init(Terminal *t)
{
    t->utf8 = XInternAtom(t->display, "UTF8_STRING", False);
    t->primary_owner = xv_create(t->paint, SELECTION_OWNER,
        SEL_RANK_NAME, "PRIMARY", NULL);
    t->clipboard_owner = xv_create(t->paint, SELECTION_OWNER,
        SEL_RANK_NAME, "CLIPBOARD", NULL);
    t->primary_item = xv_create(t->primary_owner, SELECTION_ITEM,
        SEL_TYPE, t->utf8, SEL_FORMAT, 8, SEL_COPY, FALSE,
        SEL_DATA, NULL, SEL_LENGTH, 0L, NULL);
    t->clipboard_item = xv_create(t->clipboard_owner, SELECTION_ITEM,
        SEL_TYPE, t->utf8, SEL_FORMAT, 8, SEL_COPY, FALSE,
        SEL_DATA, NULL, SEL_LENGTH, 0L, NULL);
    t->menu = xv_create(NULL, MENU, MENU_CLIENT_DATA, t,
        MENU_NOTIFY_PROC, menu_action, MENU_STRING_ITEM, "Copy", 1,
        MENU_STRING_ITEM, "Paste", 2, MENU_STRING_ITEM, "Clear Scrollback", 3, NULL);
    xv_set(t->paint, WIN_CLIENT_DATA, t, WIN_EVENT_PROC, terminal_event,
        WIN_CONSUME_EVENTS, WIN_ASCII_EVENTS, WIN_UP_ASCII_EVENTS,
        WIN_LEFT_KEYS, WIN_RIGHT_KEYS, WIN_TOP_KEYS, WIN_MOUSE_BUTTONS,
        LOC_DRAG, KBD_USE, KBD_DONE, NULL, NULL);
    XSelectInput(t->display, t->window, ExposureMask | StructureNotifyMask |
        KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
        PointerMotionMask | FocusChangeMask);
}
