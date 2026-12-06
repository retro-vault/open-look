/* Exercise panel UTF-8 through setters, event handlers and X selections.
 * The stdin protocol also permits real XIM input tests in nested Xephyr.
 */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <xview/xview.h>
#include <xview/panel.h>
#include <xview/font.h>
#include <xview/sel_pkg.h>
#include <xview_private/panel_impl.h>
#include <xview_private/pf_text_.h>
#include "../lib/olgx/ol_utf8.h"

static Frame frame;
static Panel_item field;
static int notifications;

static Panel_setting
notify_text(Panel_item item, Event *event)
{
    notifications++;
    if (event_string(event) && !strcmp(event_string(event), "deny"))
        return PANEL_NONE;
    return panel_text_notify(item, event);
}

/* A standards-compliant remote owner which offers only Latin-1 STRING.
 * xclip offers UTF8_STRING even for raw Latin-1 input, so cannot test fallback. */
static int
latin_owner(void)
{
    Display *display = XOpenDisplay(NULL);
    Window window;
    Atom clipboard;
    assert(display);
    window = XCreateSimpleWindow(display, DefaultRootWindow(display),
                                  0, 0, 1, 1, 0, 0, 0);
    clipboard = XInternAtom(display, "CLIPBOARD", False);
    XSetSelectionOwner(display, clipboard, window, CurrentTime);
    XSync(display, False);
    puts("OWNER");
    fflush(stdout);
    for (;;) {
        XEvent event, response;
        XNextEvent(display, &event);
        if (event.type != SelectionRequest) continue;
        memset(&response, 0, sizeof(response));
        response.xselection.type = SelectionNotify;
        response.xselection.display = display;
        response.xselection.requestor = event.xselectionrequest.requestor;
        response.xselection.selection = clipboard;
        response.xselection.target = event.xselectionrequest.target;
        response.xselection.time = event.xselectionrequest.time;
        if (event.xselectionrequest.target == XA_STRING) {
            Atom property = event.xselectionrequest.property;
            if (!property) property = XA_STRING;
            XChangeProperty(display, event.xselectionrequest.requestor,
                property, XA_STRING, 8, PropModeReplace,
                (const unsigned char *)"caf\xe9", 4);
            response.xselection.property = property;
        }
        XSendEvent(display, event.xselectionrequest.requestor, False, 0, &response);
        XFlush(display);
    }
}

static void
key(Panel_item item, int action, const char *text, int up)
{
    Event event;
    event_init(&event);
    event_set_id(&event, text ? (unsigned char)text[0] : action);
    event_set_action(&event, action);
    event_set_string(&event, (char *)text);
    if (up) event_set_up(&event);
    else event_set_down(&event);
    panel_accept_key(item, &event);
}

static void
value(const char *expected)
{
    const char *actual = (const char *)xv_get(field, PANEL_VALUE);
    if (strcmp(actual, expected))
        fprintf(stderr, "expected [%s], got [%s]\n", expected, actual);
    assert(strcmp(actual, expected) == 0);
    assert(ol_utf8_valid(actual, strlen(actual)));
    assert(ol_utf8_floor(actual, TEXT_PRIVATE(field)->caret_position) ==
           TEXT_PRIVATE(field)->caret_position);
}

static void
test_edits(Panel panel)
{
    const char *samples[] = { "£", "äöüß", "éèêçœ", "àèìòù", "áñ¿¡", "čšžČŠŽ" };
    size_t i;
    for (i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        xv_set(field, PANEL_VALUE, "", NULL);
        key(field, (unsigned char)samples[i][0], samples[i], 0);
        value(samples[i]);
    }
    xv_set(field, PANEL_VALUE, "ačž", NULL);
    key(field, ACTION_GO_CHAR_BACKWARD, NULL, 0);
    assert(TEXT_PRIVATE(field)->caret_position == 3);
    key(field, ACTION_ERASE_CHAR_BACKWARD, NULL, 0);
    value("až");
    key(field, ACTION_UNDO, NULL, 0);
    value("ačž");
    key(field, ACTION_ERASE_CHAR_FORWARD, NULL, 0);
    value("ač");
    xv_set(field, PANEL_VALUE, "a\xcc\x88ž", NULL);
    key(field, ACTION_GO_CHAR_BACKWARD, NULL, 0);
    assert(TEXT_PRIVATE(field)->caret_position == 3);
    key(field, ACTION_ERASE_CHAR_BACKWARD, NULL, 0);
    value("ž");
    xv_set(field, PANEL_VALUE, "", PANEL_VALUE_STORED_LENGTH, 3, NULL);
    key(field, 0xc4, "čš", 0);
    value(""); /* Reject an input commit atomically when it will not fit. */
    xv_set(field, PANEL_VALUE, "čš", NULL);
    value("č"); /* Setter truncates at a complete character. */
    xv_set(field, PANEL_VALUE_STORED_LENGTH, 1, NULL);
    value("");
    xv_set(field, PANEL_VALUE_STORED_LENGTH, 256, PANEL_VALUE, "keep", NULL);
    key(field, 0xc0, "\xc0\xaf", 0);
    value("keep");
    assert(xv_set(field, PANEL_VALUE, "\xed\xa0\x80", NULL) == XV_ERROR);
    value("keep");
    xv_set(field, PANEL_READ_ONLY, TRUE, NULL);
    key(field, 0xc4, "č", 0);
    value("keep");
    xv_set(field, PANEL_READ_ONLY, FALSE, PANEL_VALUE, "čšž", NULL);
    key(field, ACTION_SELECT_ALL, NULL, 0);
    key(field, ACTION_COPY, NULL, 1);
    {
        Selection_requestor request = xv_create(panel, SELECTION_REQUESTOR,
            SEL_RANK_NAME, "CLIPBOARD", SEL_TYPE_NAME, "UTF8_STRING", NULL);
        unsigned long length;
        int format;
        char *data = (char *)xv_get(request, SEL_DATA, &length, &format);
        if (length != 6 || format != 8)
            fprintf(stderr, "clipboard length=%lu format=%d range=%d..%d clicks=%d\n",
                    length, format, TEXT_PRIVATE(field)->seln_first[0],
                    TEXT_PRIVATE(field)->seln_last[0], TEXT_PRIVATE(field)->select_click_cnt[0]);
        assert(length == 6 && format == 8 && !memcmp(data, "čšž", 6));
        free(data);
        xv_destroy(request);
    }
    xv_set(field, PANEL_VALUE, "", NULL);
    key(field, ACTION_PASTE, NULL, 1);
    value("čšž");
    xv_set(field, PANEL_VALUE, "", PANEL_VALUE_DISPLAY_LENGTH, 4, NULL);
    key(field, 0xc4, "čšžčšžčšžčšž", 0);
    value("čšžčšžčšžčšž");
    for (i = 0; i < 12; i++) key(field, ACTION_GO_CHAR_BACKWARD, NULL, 0);
    assert(TEXT_PRIVATE(field)->caret_position == 0);
    for (i = 0; i < 12; i++) key(field, ACTION_ERASE_CHAR_FORWARD, NULL, 0);
    value("");
    xv_set(field, PANEL_VALUE_DISPLAY_LENGTH, 40,
           PANEL_VALUE, "ačšž", NULL);
    key(field, ACTION_SELECT_CHAR_BACKWARD, NULL, 0);
    key(field, ACTION_SELECT_CHAR_BACKWARD, NULL, 0);
    key(field, 0xc3, "é", 0);
    value("ačé");
    xv_set(field, PANEL_MASK_CHAR, '*', PANEL_VALUE, "čšž", NULL);
    key(field, ACTION_ERASE_CHAR_BACKWARD, NULL, 0);
    value("čš");
    xv_set(field, PANEL_MASK_CHAR, 0, PANEL_VALUE, "", NULL);
    xv_set(field, PANEL_NOTIFY_LEVEL, PANEL_ALL,
           PANEL_NOTIFY_PROC, notify_text, NULL);
    key(field, 0xc4, "č", 0);
    value("č");
    key(field, 'd', "deny", 0);
    value("č");
    assert(notifications == 2);
    xv_set(field, PANEL_NOTIFY_LEVEL, PANEL_SPECIFIED,
           PANEL_NOTIFY_STRING, "č", NULL);
    key(field, 0xc4, "ć", 0);
    assert(notifications == 2); /* Same leading byte is not the same letter. */
    key(field, 0xc4, "č", 0);
    assert(notifications == 3);
    xv_set(field, PANEL_NOTIFY_LEVEL, PANEL_SPECIFIED,
           PANEL_NOTIFY_STRING, "\n\r\t", PANEL_NOTIFY_PROC, panel_text_notify,
           PANEL_VALUE, "\xcc\x88", NULL);
    key(field, ACTION_LINE_START, NULL, 0);
    key(field, 'a', NULL, 0);
    value("a\xcc\x88");
    assert(TEXT_PRIVATE(field)->caret_position == 3);
    key(field, ACTION_ERASE_CHAR_BACKWARD, NULL, 0);
    value("");
}

static Notify_value
command(Notify_client client, int fd)
{
    char buffer[512];
    (void)client;
    (void)fd;
    if (!fgets(buffer, sizeof(buffer), stdin)) {
        xv_destroy_safe(frame);
        return NOTIFY_DONE;
    }
    if (!strcmp(buffer, "quit\n")) {
        Display *display = (Display *)xv_get(frame, XV_DISPLAY);
        XEvent close;
        memset(&close, 0, sizeof(close));
        close.xclient.type = ClientMessage;
        close.xclient.display = display;
        close.xclient.window = (Window)xv_get(frame, XV_XID);
        close.xclient.message_type = XInternAtom(display, "WM_PROTOCOLS", False);
        close.xclient.format = 32;
        close.xclient.data.l[0] = XInternAtom(display, "WM_DELETE_WINDOW", False);
        close.xclient.data.l[1] = CurrentTime;
        XSendEvent(display, close.xclient.window, False, NoEventMask, &close);
        XFlush(display);
        return NOTIFY_DONE;
    }
    if (!strncmp(buffer, "point ", 6)) {
        Item_info *ip = ITEM_PRIVATE(field);
        int pos = atoi(buffer + 6);
        int width = xv_pf_textwidth(pos, ip->value_font,
                                    (char *)xv_get(field, PANEL_VALUE)).x;
        printf("POINT %d %d\n", ip->value_rect.r_left + width,
               ip->value_rect.r_top + ip->value_rect.r_height / 2);
        fflush(stdout);
        return NOTIFY_DONE;
    }
    if (!strcmp(buffer, "paste\n")) key(field, ACTION_PASTE, NULL, 1);
    if (!strcmp(buffer, "select\n")) key(field, ACTION_SELECT_ALL, NULL, 0);
    if (!strcmp(buffer, "copy\n")) {
        key(field, ACTION_SELECT_ALL, NULL, 0);
        key(field, ACTION_COPY, NULL, 1);
    }
    if (!strcmp(buffer, "reset\n")) xv_set(field, PANEL_VALUE, "", NULL);
    if (!strncmp(buffer, "set ", 4)) {
        buffer[strcspn(buffer, "\n")] = 0;
        xv_set(field, PANEL_VALUE, buffer + 4, NULL);
    }
    {
        const unsigned char *s = (const unsigned char *)xv_get(field, PANEL_VALUE);
        printf("VALUE ");
        while (*s) printf("%02x", *s++);
        printf(" %d\n", TEXT_PRIVATE(field)->caret_position);
        fflush(stdout);
    }
    return NOTIFY_DONE;
}

int
main(int argc, char **argv)
{
    Panel panel;
    if (argc > 1 && !strcmp(argv[1], "--latin-owner")) return latin_owner();
    xv_init(XV_INIT_ARGC_PTR_ARGV, &argc, argv, NULL);
    frame = xv_create(NULL, FRAME, FRAME_LABEL, "UTF-8 panel test",
                      XV_WIDTH, 640, XV_HEIGHT, 250, NULL);
    panel = xv_create(frame, PANEL, NULL);
    field = xv_create(panel, PANEL_TEXT, PANEL_LABEL_STRING, "Text:",
                      PANEL_VALUE_STORED_LENGTH, 256,
                      PANEL_VALUE_DISPLAY_LENGTH, 40, NULL);
    if (!ol_utf8_enabled()) {
        xv_set(field, PANEL_VALUE, "\xe4\xf6\xfc", NULL);
        assert(!strcmp((char *)xv_get(field, PANEL_VALUE), "\xe4\xf6\xfc"));
        xv_destroy(frame);
        puts("Legacy Latin-1 mode passed");
        return 0;
    }
    assert(!ol_utf8_valid("\xf4\x90\x80\x80", 4));
    assert(!ol_utf8_valid("\xe2\x82", 2));
    assert(!ol_utf8_valid("\x80", 1));
    assert(ol_utf8_valid("\xf0\x9f\x98\x80", 4));
    test_edits(panel);
    xv_set(field, PANEL_VALUE_STORED_LENGTH, 1024, NULL);
    xv_create(panel, PANEL_BUTTON, PANEL_NEXT_ROW, -1,
              PANEL_LABEL_STRING, "£ äöüß éçœ àìò áñ čšžČŠŽ", NULL);
    xv_create(panel, PANEL_LIST, PANEL_NEXT_ROW, -1,
              PANEL_LIST_WIDTH, 250, PANEL_LIST_DISPLAY_ROWS, 3,
              PANEL_LIST_STRINGS, "Deutsch: äöüß", "Français: éèçœ",
                  "Slovenščina: čšžČŠŽ", NULL, NULL);
    puts("UTF-8 panel setter, edit, selection, clipboard and scrolling tests passed");
    printf("READY %lu\n", (unsigned long)xv_get(panel, XV_XID));
    fflush(stdout);
    notify_set_input_func(frame, command, STDIN_FILENO);
    xv_main_loop(frame);
    puts("CLOSED");
    return 0;
}
