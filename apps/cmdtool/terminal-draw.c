/* Pango/Cairo terminal renderer with font fallback, ligatures, joined emoji,
 * styled underlines, box/block drawing and premultiplied inline images. */
#include "terminal.h"
#include <cairo-xlib.h>
#include <fontconfig/fontconfig.h>
#include <xview/defaults.h>
#include <stdio.h>
#include <string.h>

static void
rgb(Terminal *t, cairo_t *cr, VTermColor color)
{
    vterm_screen_convert_color_to_rgb(t->model.screen, &color);
    cairo_set_source_rgb(cr, color.rgb.red / 255.0, color.rgb.green / 255.0,
                         color.rgb.blue / 255.0);
}

static void
default_color(Terminal *t, const char *resource, const char *class,
              const char *fallback, VTermColor *result)
{
    const char *name = defaults_get_string((char *)resource, (char *)class,
                                           (char *)fallback);
    XColor value;
    if (!XParseColor(t->display, t->colormap, name, &value))
        XParseColor(t->display, t->colormap, fallback, &value);
    vterm_color_rgb(result, value.red / 257, value.green / 257, value.blue / 257);
}

int
terminal_draw_init(Terminal *t)
{
    XWindowAttributes attributes;
    XGetWindowAttributes(t->display, t->window, &attributes);
    t->visual = attributes.visual; t->colormap = attributes.colormap;
    t->depth = attributes.depth;
    const char *home = getenv("OPENWINHOME");
    if (!home || !*home) home = OPENWINHOME_DEFAULT;
    size_t size = strlen(home) + 100;
    char *path = malloc(size);
    if (path) {
        snprintf(path, size, "%s/share/fonts/openlook/terminal/SymbolsNerdFontMono-Regular.ttf", home);
        FcConfigAppFontAddFile(NULL, (const FcChar8 *)path);
        free(path);
    }
    PangoFontMap *map = pango_cairo_font_map_get_default();
    PangoContext *context = pango_font_map_create_context(map);
    t->layout = pango_layout_new(context);
    g_object_unref(context);
    const char *name = defaults_get_string("cmdtool.terminalFont", "Cmdtool.TerminalFont",
                                           "Fira Code,monospace 11");
    t->font = pango_font_description_from_string(name);
    if (!t->layout || !t->font) return 0;
    pango_layout_set_font_description(t->layout, t->font);
    pango_layout_set_text(t->layout, "M", 1);
    pango_layout_get_pixel_size(t->layout, &t->cell_width, &t->cell_height);
    if (t->cell_width < 1) t->cell_width = 9;
    if (t->cell_height < 1) t->cell_height = 18;
    t->ascent = pango_layout_get_baseline(t->layout) / PANGO_SCALE;
    t->gc = XCreateGC(t->display, t->window, 0, NULL);
    VTermColor fg, bg;
    default_color(t, "window.color.foreground", "Window.Color.Foreground", "#202020", &fg);
    default_color(t, "window.color.background", "Window.Color.Background", "#ffffff", &bg);
    vterm_state_set_default_colors(vterm_obtain_state(t->model.vt), &fg, &bg);
    vterm_screen_reset(t->model.screen, 1);
    return 1;
}

static void
colors(Terminal *t, int row, int col, VTermScreenCell *cell,
       const TerminalExtra *extra, VTermColor *fg, VTermColor *bg)
{
    int reverse = cell->attrs.reverse ^ t->model.reverse ^ terminal_selected(t, row, col);
    if (!t->model.offset && t->model.cursor_visible &&
        row == t->model.cursor.row && col == t->model.cursor.col) reverse = !reverse;
    *fg = reverse ? cell->bg : cell->fg;
    *bg = reverse ? cell->fg : cell->bg;
    vterm_screen_convert_color_to_rgb(t->model.screen, fg);
    vterm_screen_convert_color_to_rgb(t->model.screen, bg);
    if (extra->dim) {
        fg->rgb.red = (fg->rgb.red + bg->rgb.red) / 2;
        fg->rgb.green = (fg->rgb.green + bg->rgb.green) / 2;
        fg->rgb.blue = (fg->rgb.blue + bg->rgb.blue) / 2;
    }
}

static void
underline(Terminal *t, cairo_t *cr, const TerminalExtra *e,
          VTermColor fg, double x, double y, double width)
{
    rgb(t, cr, e->underline_color ? e->line_color : fg);
    double base = y + t->cell_height - 2;
    cairo_set_line_width(cr, 1);
    if (e->underline == 3) {
        cairo_move_to(cr, x, base);
        for (double p = x; p < x + width; p += 4)
            cairo_curve_to(cr, p+1, base-2, p+3, base+2, p+4, base);
        cairo_stroke(cr);
    } else if (e->underline == 4) {
        for (double p = x + 1; p < x + width; p += 3) {
            cairo_rectangle(cr, p, base, 1, 1); cairo_fill(cr);
        }
    } else {
        if (e->underline == 5) { double dash[] = {4, 2}; cairo_set_dash(cr, dash, 2, 0); }
        cairo_move_to(cr, x, base + 0.5); cairo_line_to(cr, x + width, base + 0.5);
        cairo_stroke(cr); cairo_set_dash(cr, NULL, 0, 0);
        if (e->underline == 2) {
            cairo_rectangle(cr, x, base - 2, width, 1); cairo_fill(cr);
        }
    }
}

static int
box(cairo_t *cr, uint32_t code, double x, double y, double w, double h)
{
    if (code >= 0x2581 && code <= 0x2588) {
        double height = h * (code - 0x2580) / 8;
        cairo_rectangle(cr, x, y+h-height, w, height); cairo_fill(cr); return 1;
    }
    if (code >= 0x2591 && code <= 0x2593) {
        for (int yy = 0; yy < (int)h; yy++) for (int xx = 0; xx < (int)w; xx++) {
            int rank = ((xx & 1) << 1) | (yy & 1);
            if (rank < (int)(code - 0x2590)) {
                cairo_rectangle(cr, x+xx, y+yy, 1, 1); cairo_fill(cr);
            }
        }
        return 1;
    }
    if (code != 0x2500 && code != 0x2502 && (code < 0x256d || code > 0x2570)) return 0;
    double mx = x + w/2, my = y + h/2;
    cairo_set_line_width(cr, 1);
    if (code == 0x2500) { cairo_move_to(cr,x,my); cairo_line_to(cr,x+w,my); }
    if (code == 0x2502) { cairo_move_to(cr,mx,y); cairo_line_to(cr,mx,y+h); }
    if (code == 0x256d) {
        cairo_move_to(cr,mx,y+h); cairo_line_to(cr,mx,my+2);
        cairo_curve_to(cr,mx,my,mx+2,my,mx+3,my); cairo_line_to(cr,x+w,my);
    }
    if (code == 0x256e) {
        cairo_move_to(cr,x,my); cairo_line_to(cr,mx-2,my);
        cairo_curve_to(cr,mx,my,mx,my+2,mx,my+3); cairo_line_to(cr,mx,y+h);
    }
    if (code == 0x256f) {
        cairo_move_to(cr,mx,y); cairo_line_to(cr,mx,my-2);
        cairo_curve_to(cr,mx,my,mx-2,my,mx-3,my); cairo_line_to(cr,x,my);
    }
    if (code == 0x2570) {
        cairo_move_to(cr,mx,y); cairo_line_to(cr,mx,my-2);
        cairo_curve_to(cr,mx,my,mx+2,my,mx+3,my); cairo_line_to(cr,x+w,my);
    }
    cairo_stroke(cr); return 1;
}

static size_t
cell_text(const VTermScreenCell *cell, const TerminalExtra *extra, char *text)
{
    if (extra->grapheme[0]) { strcpy(text, extra->grapheme); return strlen(text); }
    size_t n = 0;
    for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell->chars[i]; i++)
        n += g_unichar_to_utf8(cell->chars[i], text + n);
    if (!n) text[n++] = ' ';
    text[n] = 0; return n;
}

static void
images(Terminal *t, cairo_t *cr)
{
    for (TerminalImage *image = t->model.images; image; image = image->next) {
        if (image->hidden) continue;
        double x = image->col * t->cell_width;
        double y = (image->row + t->model.offset) * t->cell_height;
        double width = image->columns ? (double)image->columns * t->cell_width : image->width;
        double height = image->rows ? (double)image->rows * t->cell_height : image->height;
        if (y + height < 0 || y >= t->height) continue;
        cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                             image->width, image->height);
        if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
            cairo_surface_destroy(surface); continue;
        }
        unsigned char *pixels = cairo_image_surface_get_data(surface);
        int stride = cairo_image_surface_get_stride(surface);
        for (int row = 0; row < image->height; row++) for (int col = 0; col < image->width; col++) {
            const unsigned char *p = image->rgba + ((size_t)row * image->width + col) * 4;
            uint32_t pixel = ((uint32_t)p[3] << 24) | ((p[0] * p[3] / 255) << 16) |
                ((p[1] * p[3] / 255) << 8) | (p[2] * p[3] / 255);
            memcpy(pixels + row * stride + col * 4, &pixel, 4);
        }
        cairo_surface_mark_dirty(surface);
        cairo_save(cr); cairo_translate(cr, x, y);
        cairo_scale(cr, width / image->width, height / image->height);
        cairo_set_source_surface(cr, surface, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
        cairo_paint(cr); cairo_restore(cr); cairo_surface_destroy(surface);
    }
}

void
terminal_draw(Terminal *t)
{
    if (!t->layout || t->width < 1 || t->height < 1 || t->closing) return;
    if (!t->surface) {
        t->buffer = XCreatePixmap(t->display, t->window, t->width, t->height, t->depth);
        t->surface = cairo_xlib_surface_create(t->display, t->buffer, t->visual, t->width, t->height);
    }
    cairo_t *cr = cairo_create(t->surface);
    VTermColor fg, bg;
    vterm_state_get_default_colors(vterm_obtain_state(t->model.vt), &fg, &bg);
    rgb(t, cr, bg); cairo_paint(cr);
    for (int row = 0; row < t->model.rows; row++) {
        for (int col = 0; col < t->model.columns; col++) {
            VTermScreenCell cell;
            terminal_model_cell(&t->model, row, col, &cell);
            if (cell.chars[0] == (uint32_t)-1) continue;
            const TerminalExtra *extra = terminal_model_extra(&t->model, row, col);
            colors(t,row,col,&cell,extra,&fg,&bg);
            rgb(t,cr,bg); cairo_rectangle(cr,col*t->cell_width,row*t->cell_height,
                (cell.width == 2 ? 2 : 1)*t->cell_width,t->cell_height); cairo_fill(cr);
        }
        for (int col = 0; col < t->model.columns; ) {
            VTermScreenCell cell;
            terminal_model_cell(&t->model, row, col, &cell);
            if (cell.chars[0] == (uint32_t)-1) { col++; continue; }
            const TerminalExtra *extra = terminal_model_extra(&t->model, row, col);
            colors(t,row,col,&cell,extra,&fg,&bg);
            int cells = cell.width == 2 ? 2 : 1;
            char text[8192]; size_t bytes = cell_text(&cell,extra,text);
            /* Shape adjacent ASCII cells together to preserve programming
             * ligatures; wide glyphs/clusters keep their exact cell allocation. */
            while (!extra->grapheme[0] && cell.chars[0] < 128 &&
                   col + cells < t->model.columns && bytes + 100 < sizeof(text)) {
                VTermScreenCell next;
                terminal_model_cell(&t->model,row,col+cells,&next);
                const TerminalExtra *e = terminal_model_extra(&t->model,row,col+cells);
                VTermColor f,b; colors(t,row,col+cells,&next,e,&f,&b);
                if (next.chars[0] >= 128 || next.width == 2 || e->grapheme[0] ||
                    memcmp(&cell.attrs,&next.attrs,sizeof(cell.attrs)) ||
                    memcmp(extra,e,sizeof(*e)) || !vterm_color_is_equal(&fg,&f) ||
                    !vterm_color_is_equal(&bg,&b)) break;
                bytes += cell_text(&next,e,text+bytes); cells++;
            }
            double x = col*t->cell_width, y = row*t->cell_height, width = cells*t->cell_width;
            rgb(t,cr,fg);
            if (!box(cr,cell.chars[0],x,y,width,t->cell_height)) {
                PangoFontDescription *font = pango_font_description_copy(t->font);
                pango_font_description_set_weight(font,cell.attrs.bold?PANGO_WEIGHT_BOLD:PANGO_WEIGHT_NORMAL);
                pango_font_description_set_style(font,cell.attrs.italic?PANGO_STYLE_ITALIC:PANGO_STYLE_NORMAL);
                if (extra->grapheme[0]) pango_font_description_set_family(font,"Noto Color Emoji");
                pango_layout_set_font_description(t->layout,font);
                pango_layout_set_text(t->layout,text,bytes);
                int natural_width,natural_height;
                pango_layout_get_pixel_size(t->layout,&natural_width,&natural_height);
                cairo_save(cr); cairo_rectangle(cr,x,y,width,t->cell_height); cairo_clip(cr);
                cairo_translate(cr,x,y+(t->cell_height-natural_height)/2.0);
                if (natural_width > 0) cairo_scale(cr,width/natural_width,1);
                cairo_move_to(cr,0,0); pango_cairo_show_layout(cr,t->layout); cairo_restore(cr);
                pango_font_description_free(font);
            }
            if (extra->underline) underline(t,cr,extra,fg,x,y,width);
            rgb(t,cr,fg);
            if (extra->overline) { cairo_rectangle(cr,x,y+1,width,1); cairo_fill(cr); }
            if (cell.attrs.strike) { cairo_rectangle(cr,x,y+t->ascent/2,width,1); cairo_fill(cr); }
            col += cells;
        }
    }
    images(t,cr);
    cairo_destroy(cr); cairo_surface_flush(t->surface);
    XCopyArea(t->display,t->buffer,t->window,t->gc,0,0,t->width,t->height,0,0);
    t->model.dirty = 0;
    if (t->model.title[0]) xv_set(t->frame,FRAME_LABEL,t->model.title,NULL);
}

void
terminal_draw_destroy(Terminal *t)
{
    if (t->surface) cairo_surface_destroy(t->surface);
    if (t->buffer) XFreePixmap(t->display,t->buffer);
    if (t->gc) XFreeGC(t->display,t->gc);
    if (t->layout) g_object_unref(t->layout);
    if (t->font) pango_font_description_free(t->font);
}
