/* Protocol-level regression tests, independent of the native text renderer. */
#include "../apps/cmdtool/terminal-model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static TerminalModel model;
static char output[4096];
static size_t output_length;
static void capture(const char *data, size_t length, void *user)
{
    (void)user;
    assert(output_length + length < sizeof(output));
    memcpy(output + output_length, data, length);
    output_length += length; output[output_length] = 0;
}
static void reset(int rows, int cols)
{
    if (model.vt) terminal_model_destroy(&model);
    memset(&model, 0, sizeof(model));
    output_length = 0; output[0] = 0;
    assert(terminal_model_init(&model, rows, cols, capture, NULL));
}
static void feed(const char *text) { terminal_model_feed(&model, text, strlen(text)); }
static VTermScreenCell cell(int row, int col)
{
    VTermScreenCell result;
    terminal_model_cell(&model, row, col, &result);
    return result;
}
static int find_row(const char *label)
{
    for (int row = 0; row < model.rows; row++) {
        char line[256];
        for (int col = 0; col < model.columns; col++) {
            uint32_t c = cell(row, col).chars[0];
            line[col] = c > 0 && c < 128 ? (char)c : ' ';
        }
        line[model.columns] = 0;
        if (strstr(line, label)) return row;
    }
    return -1;
}
int main(int argc, char **argv)
{
    reset(10, 80);
    feed("\033[38;5;196;48;2;1;2;3mR");
    VTermScreenCell c = cell(0, 0);
    vterm_screen_convert_color_to_rgb(model.screen, &c.fg);
    vterm_screen_convert_color_to_rgb(model.screen, &c.bg);
    assert(c.chars[0] == 'R' && c.fg.rgb.red == 255 && c.fg.rgb.green == 0);
    assert(c.bg.rgb.red == 1 && c.bg.rgb.green == 2 && c.bg.rgb.blue == 3);
    assert(!terminal_model_extra(&model, 0, 0)->dim);
    feed("\033[0;2;3;53;4:3;58:2::255:0:0mS");
    const TerminalExtra *e = terminal_model_extra(&model, 0, 1);
    assert(e->dim && e->overline && e->underline == 3 && e->underline_color);
    assert(e->line_color.rgb.red == 255 && cell(0, 1).attrs.italic);
    feed("\033[0mN");
    e = terminal_model_extra(&model, 0, 2);
    assert(!e->dim && !e->overline && !e->underline);
    const char *clusters[] = {"👍", "👍🏽", "🇬🇧", "👨‍👩‍👧"};
    for (int i = 0; i < 4; i++) {
        reset(10, 80); feed("|");
        for (const char *p = clusters[i]; *p; p++) terminal_model_feed(&model, p, 1);
        feed("|");
        assert(cell(0, 3).chars[0] == '|');
        assert(!strcmp(terminal_model_extra(&model, 0, 1)->grapheme, clusters[i]));
    }
    reset(10, 80);
    feed("\033]8;;https://example.org\033\\link\033]8;;\033\\plain");
    assert(terminal_model_extra(&model, 0, 0)->link == 1);
    assert(!terminal_model_extra(&model, 0, 4)->link);
    assert(!strcmp(model.links[0], "https://example.org"));
    feed("\033[>q\033[6n");
    assert(strstr(output, "OpenLook Cmdtool 1.0") && strstr(output, "\033[1;10R"));
    reset(3, 20);
    feed("\033[4:3mfirst\033[0m\r\nsecond\r\nthird\r\nfourth");
    assert(model.count == 1 && cell(0, 0).chars[0] == 's');
    terminal_model_scroll(&model, 1);
    assert(cell(0, 0).chars[0] == 'f');
    assert(terminal_model_extra(&model, 0, 0)->underline == 3);
    terminal_model_scroll(&model, -1);
    feed("\033[?1049hALT\033[?1049l");
    assert(!model.alternate && cell(0, 0).chars[0] == 's');
    vterm_keyboard_key(model.vt, VTERM_KEY_UP, VTERM_MOD_NONE);
    assert(!strcmp(output, "\033[A"));
    output_length = 0; output[0] = 0;
    feed("\033[?1h");
    vterm_keyboard_key(model.vt, VTERM_KEY_UP, VTERM_MOD_NONE);
    assert(!strcmp(output, "\033OA"));
    output_length = 0; output[0] = 0;
    feed("\033[?2004h");
    vterm_keyboard_start_paste(model.vt); vterm_keyboard_end_paste(model.vt);
    assert(!strcmp(output, "\033[200~\033[201~"));
    reset(10,80);
    feed("\033[4:3mMAIN\033[0m\033[?1049hALT\033[?1049l");
    assert(cell(0,0).chars[0] == 'M');
    assert(terminal_model_extra(&model,0,0)->underline == 3);
    reset(3, 20);
    feed("\033[4:3mfirst\033[0m\r\nsecond\r\nthird\r\nfourth");
    terminal_model_resize(&model, 5, 25);
    assert(cell(0, 0).chars[0] == 'f');
    assert(terminal_model_extra(&model, 0, 0)->underline == 3);
    terminal_model_resize(&model, 2, 15);
    terminal_model_resize(&model, 5, 25);
    assert(cell(0, 0).chars[0] == 'f');
    assert(terminal_model_extra(&model, 0, 0)->underline == 3);
    reset(10, 80);
    feed("\033[38;5\030OK");
    assert(cell(0, 0).chars[0] == 'O' && cell(0, 1).chars[0] == 'K');
    feed("\033_Ga=T,f=32,s=1,v=1,i=7,m=1;/wAA\033\\");
    assert(!model.images);
    feed("\033_Gm=0;/w==\033\\");
    assert(model.images && model.images->id == 7 && !model.images->hidden);
    assert(model.images->rgba[0] == 255 && model.images->rgba[3] == 255);
    feed("\033_Ga=d,i=7;\033\\");
    assert(!model.images);
    feed("\033_Ga=T,f=32,s=2147483647,v=2147483647;AAAA\033\\");
    feed("\033_Ga=T,t=f;L2V0Yy9wYXNzd2Q=\033\\");
    assert(!model.images && strstr(output, "EINVAL") && strstr(output, "ENOTSUP"));
    if (argc > 1) {
        reset(80, 110);
        /* The fixture is captured without a PTY's ONLCR line discipline. */
        feed("\033[20h");
        FILE *file = fopen(argv[1], "rb"); assert(file);
        char buffer[137]; size_t length;
        while ((length = fread(buffer, 1, sizeof(buffer), file)))
            terminal_model_feed(&model, buffer, length);
        fclose(file);
        int row = find_row("24-bit"); assert(row >= 0);
        c = cell(row, 14); vterm_screen_convert_color_to_rgb(model.screen, &c.bg);
        assert(c.bg.rgb.red == 0);
        c = cell(row, 45); vterm_screen_convert_color_to_rgb(model.screen, &c.bg);
        assert(c.bg.rgb.red == 255 && c.bg.rgb.green == 0);
        row = find_row("emoji"); assert(row >= 0);
        for (int i = 0; i < 5; i++) assert(cell(row, 14 + i * 3).chars[0] == '|');
        row = find_row("coloured"); assert(row >= 0);
        assert(terminal_model_extra(&model, row, 14)->underline_color);
        int red = 0, green = 0;
        for (TerminalImage *image = model.images; image; image = image->next) {
            if (image->rgba[0] == 255 && image->rgba[1] == 0) red++;
            if (image->rgba[0] == 0 && image->rgba[1] == 200) green++;
        }
        assert(red == 1 && green == 1);
    }
    terminal_model_destroy(&model);
    puts("Terminal protocol, attributes, UTF-8/emoji, history, keys, images and visual-script model passed.");
    return 0;
}
