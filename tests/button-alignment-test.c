/* Compare actual rendered label pixels for all alignments and button states. */
#undef NDEBUG
#include <olgx/olgx.h>
#include <X11/Xutil.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 260, HEIGHT = 120, X = 20, Y = 20, BW = 220, BH = 80 };
typedef struct { int left, top, right, bottom, count; } Bounds;
static Display *display;
static Graphics_info *info;
static GC clear_gc;
static unsigned long background;

static Pixmap surface(void)
{
    Pixmap pixmap = XCreatePixmap(display, DefaultRootWindow(display),
                                  WIDTH, HEIGHT, DefaultDepth(display, 0));
    XSetForeground(display, clear_gc, background);
    XFillRectangle(display, pixmap, clear_gc, 0, 0, WIDTH, HEIGHT);
    return pixmap;
}

static XImage *render(int width, int height, void *label, int state,
                      int vertical, int horizontal, int extended)
{
    Pixmap pixmap = surface();
    if (extended)
        olgx_draw_button_aligned(info, pixmap, X, Y, width, height, label,
                                 state, vertical, horizontal);
    else
        olgx_draw_button(info, pixmap, X, Y, width, height, label, state);
    XImage *image = XGetImage(display, pixmap, 0, 0, WIDTH, HEIGHT, AllPlanes, ZPixmap);
    assert(image);
    XFreePixmap(display, pixmap);
    return image;
}

static int equal(XImage *a, XImage *b)
{
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            if (XGetPixel(a, x, y) != XGetPixel(b, x, y)) return 0;
    return 1;
}

static Bounds difference(XImage *image, XImage *base, int width, int height, int state)
{
    Bounds bounds = {WIDTH, HEIGHT, -1, -1, 0};
    int right = X + width - ButtonEndcap_Width(info) -
        ((state & OLGX_MENU_MARK) ? MenuMark_Width(info) : 0);
    int bottom = Y + (height ? height : Button_Height(info)) - 2;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            if (XGetPixel(image, x, y) == XGetPixel(base, x, y)) continue;
            /* Text must never paint over rounded caps, borders or menu marks. */
            assert(x >= X + ButtonEndcap_Width(info) && x < right);
            assert(y >= Y + 2 && y < bottom);
            if (x < bounds.left) bounds.left = x;
            if (x > bounds.right) bounds.right = x;
            if (y < bounds.top) bounds.top = y;
            if (y > bounds.bottom) bounds.bottom = y;
            bounds.count++;
        }
    }
    return bounds;
}

int main(void)
{
    display = XOpenDisplay(NULL);
    assert(display);
    XFontStruct *glyph = XLoadQueryFont(display, "olglyph-12");
    XFontStruct *font = XLoadQueryFont(display, "fixed");
    assert(glyph && font);
    clear_gc = XCreateGC(display, DefaultRootWindow(display), 0, NULL);
    unsigned long colors[5];
    const char *names[] = {"white", "black", "gray80", "gray60", "gray40"};
    for (int i = 0; i < 5; i++) {
        XColor color, exact;
        assert(XAllocNamedColor(display, DefaultColormap(display, 0), names[i], &color, &exact));
        colors[i] = color.pixel;
    }
    int vertical[] = {OLGX_ALIGN_TOP, OLGX_ALIGN_CENTER, OLGX_ALIGN_BOTTOM};
    int horizontal[] = {OLGX_ALIGN_LEFT, OLGX_ALIGN_CENTER, OLGX_ALIGN_RIGHT};
    int states[] = {OLGX_NORMAL, OLGX_INVOKED, OLGX_DEFAULT, OLGX_BUSY,
                   OLGX_INACTIVE, OLGX_MENU_ITEM | OLGX_ERASE,
                   OLGX_VERT_MENU_MARK, OLGX_INVOKED | OLGX_INACTIVE};
    for (int mode = 0; mode <= 1; mode++) {
        info = olgx_initialize(display, 0, mode, glyph, font, colors, NULL);
        assert(info);
        background = colors[mode ? OLGX_BG1 : OLGX_WHITE];
        for (size_t s = 0; s < sizeof(states) / sizeof(states[0]); s++) {
            int state = states[s];
            XImage *base = render(BW, BH, NULL, state, 0, 0, 0);
            Bounds bounds[3][3];
            XImage *legacy_before = render(BW, BH, "Label", state, 0, 0, 0);
            for (int v = 0; v < 3; v++) for (int h = 0; h < 3; h++) {
                XImage *image = render(BW, BH, "Label", state, vertical[v], horizontal[h], 1);
                bounds[v][h] = difference(image, base, BW, BH, state);
                assert(bounds[v][h].count > 0);
                XDestroyImage(image);
            }
            for (int i = 0; i < 3; i++) {
                assert(bounds[i][0].left < bounds[i][1].left);
                assert(bounds[i][1].left < bounds[i][2].left);
                assert(abs(bounds[i][0].left + bounds[i][2].left - 2*bounds[i][1].left) <= 2);
                assert(bounds[0][i].top < bounds[1][i].top);
                assert(bounds[1][i].top < bounds[2][i].top);
                assert(abs(bounds[0][i].top + bounds[2][i].top - 2*bounds[1][i].top) <= 2);
            }
            XImage *center = render(BW, BH, "Label", state, 0, 0, 1);
            XImage *fallback = render(BW, BH, "Label", state, -77, 999, 1);
            assert(equal(center, fallback));
            XImage *legacy_after = render(BW, BH, "Label", state, 0, 0, 0);
            assert(equal(legacy_before, legacy_after));
            XDestroyImage(legacy_before); XDestroyImage(legacy_after);
            XDestroyImage(base); XDestroyImage(center); XDestroyImage(fallback);
        }
        int widths[] = {BW, 2*ButtonEndcap_Width(info) + 3};
        int heights[] = {0, 8, BH};
        for (int w = 0; w < 2; w++) for (int h = 0; h < 3; h++) {
            XImage *base = render(widths[w], heights[h], NULL, OLGX_NORMAL, 0, 0, 0);
            XImage *image = render(widths[w], heights[h],
                "An oversized label that must stay within its button", OLGX_NORMAL,
                OLGX_ALIGN_BOTTOM, OLGX_ALIGN_RIGHT, 1);
            difference(image, base, widths[w], heights[h], OLGX_NORMAL);
            XDestroyImage(base); XDestroyImage(image);
        }
        if (getenv("OPENLOOK_UTF8") && !strcmp(getenv("OPENLOOK_UTF8"), "1")) {
            XImage *base = render(BW, BH, NULL, 0, 0, 0, 0);
            XImage *image = render(BW, BH, "čšž café", 0, 0, 0, 1);
            assert(difference(image, base, BW, BH, 0).count > 0);
            XDestroyImage(base); XDestroyImage(image);
        }
        XImage *more_base = render(BW, BH, NULL, OLGX_VERT_MENU_MARK, 0, 0, 0);
        char long_label[200];
        memset(long_label, 'W', sizeof(long_label) - 1);
        long_label[sizeof(long_label) - 1] = 0;
        XImage *more = render(BW, BH, long_label,
            OLGX_VERT_MENU_MARK | OLGX_MORE_ARROW, 0, 0, 1);
        assert(difference(more, more_base, BW, BH, OLGX_VERT_MENU_MARK).count > 0);
        XDestroyImage(more_base); XDestroyImage(more);
        Pixmap label_pixmap = surface();
        Pixlabel label = {label_pixmap, 12, 10};
        XImage *old = render(BW, BH, &label, OLGX_LABEL_IS_PIXMAP, 0, 0, 0);
        XImage *aligned = render(BW, BH, &label, OLGX_LABEL_IS_PIXMAP,
                                  OLGX_ALIGN_BOTTOM, OLGX_ALIGN_RIGHT, 1);
        assert(equal(old, aligned));
        XDestroyImage(old); XDestroyImage(aligned);
        Ximlabel image_label = {XGetImage(display, label_pixmap, 0, 0, 12, 10,
                                         AllPlanes, ZPixmap), 12, 10};
        assert(image_label.ximage);
        old = render(BW, BH, &image_label, OLGX_LABEL_IS_XIMAGE, 0, 0, 0);
        aligned = render(BW, BH, &image_label, OLGX_LABEL_IS_XIMAGE,
                          OLGX_ALIGN_TOP, OLGX_ALIGN_LEFT, 1);
        assert(equal(old, aligned));
        XDestroyImage(old); XDestroyImage(aligned);
        XDestroyImage(image_label.ximage); XFreePixmap(display, label_pixmap);
        olgx_destroy(info);
    }
    XFreeGC(display, clear_gc);
    XFreeFont(display, glyph); XFreeFont(display, font);
    XCloseDisplay(display);
    puts("Button alignment: nine positions, defaults, states, clipping, image labels and legacy GC isolation passed.");
    return 0;
}
