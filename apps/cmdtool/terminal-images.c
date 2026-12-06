/* Bounded inline Sixel and Kitty graphics decoding. Kitty transfers are
 * in-band only: terminal output cannot request reads of local files. */
#define _POSIX_C_SOURCE 200809L
#include "terminal-model.h"
#include <png.h>
#include <sixel.h>
#include <zlib.h>
#include <stdio.h>
#include <string.h>

enum { IMAGE_LIMIT = 16 * 1024 * 1024, PIXEL_LIMIT = IMAGE_LIMIT / 4 };

static void *limited_malloc(size_t n) { return n <= IMAGE_LIMIT ? malloc(n) : NULL; }
static void *limited_calloc(size_t n, size_t size)
{
    return size && n <= IMAGE_LIMIT / size ? calloc(n, size) : NULL;
}
static void *limited_realloc(void *p, size_t n)
{
    return n <= IMAGE_LIMIT ? realloc(p, n) : NULL;
}

void
terminal_images_clear(TerminalModel *m)
{
    while (m->images) {
        TerminalImage *next = m->images->next;
        free(m->images->rgba); free(m->images); m->images = next;
    }
}

static TerminalImage *
image_new(TerminalModel *m, int width, int height)
{
    if (width < 1 || height < 1 || width > 4096 || height > 4096 ||
        (size_t)width * height > PIXEL_LIMIT) return NULL;
    TerminalImage *image = calloc(1, sizeof(*image));
    if (!image) return NULL;
    image->rgba = malloc((size_t)width * height * 4);
    if (!image->rgba) { free(image); return NULL; }
    image->width = width; image->height = height;
    VTermPos pos;
    vterm_state_get_cursorpos(vterm_obtain_state(m->vt), &pos);
    image->row = pos.row; image->col = pos.col;
    image->next = m->images; m->images = image;
    size_t bytes = 0;
    int count = 0;
    TerminalImage **link = &m->images;
    while (*link) {
        TerminalImage *current = *link;
        bytes += (size_t)current->width * current->height * 4;
        if (++count > 64 || bytes > 2 * IMAGE_LIMIT) {
            *link = current->next; free(current->rgba); free(current);
        } else link = &current->next;
    }
    m->dirty = 1;
    return image;
}

static void
sixel(TerminalModel *m, const char *s, size_t length)
{
    /* Only DCS ... q is Sixel; other DCS strings remain inert here. */
    size_t q = 2;
    while (q < length && ((s[q] >= '0' && s[q] <= '9') || s[q] == ';')) q++;
    if (q >= length || s[q] != 'q') return;
    sixel_allocator_t *allocator = NULL;
    if (!SIXEL_SUCCEEDED(sixel_allocator_new(&allocator, limited_malloc,
        limited_calloc, limited_realloc, free))) return;
    unsigned char *pixels = NULL, *palette = NULL;
    int width = 0, height = 0, colors = 0;
    SIXELSTATUS status = sixel_decode_raw((unsigned char *)s, length, &pixels,
        &width, &height, &palette, &colors, allocator);
    if (SIXEL_SUCCEEDED(status) && pixels && palette && colors > 0) {
        TerminalImage *image = image_new(m, width, height);
        if (image) for (size_t i = 0; i < (size_t)width * height; i++) {
            int index = pixels[i] < colors ? pixels[i] : 0;
            image->rgba[4*i] = palette[3*index];
            image->rgba[4*i+1] = palette[3*index+1];
            image->rgba[4*i+2] = palette[3*index+2];
            image->rgba[4*i+3] = 255;
        }
    }
    free(pixels); free(palette);
    sixel_allocator_unref(allocator);
}

static const char *
parameter(const char *header, char key)
{
    for (const char *p = header; p && *p; ) {
        if (p[0] == key && p[1] == '=') return p + 2;
        p = strchr(p, ',');
        if (p) p++;
    }
    return NULL;
}

static int
number(const char *header, char key, int fallback)
{
    const char *value = parameter(header, key);
    if (!value) return fallback;
    char *end;
    long n = strtol(value, &end, 10);
    return end != value && n >= 0 && n <= 0x7fffffff ? (int)n : fallback;
}

static int
letter(const char *header, char key, int fallback)
{
    const char *value = parameter(header, key);
    return value ? *value : fallback;
}

static unsigned char *
base64(const char *s, size_t length, size_t *size)
{
    if (length > IMAGE_LIMIT) return NULL;
    unsigned char *out = malloc(length / 4 * 3 + 3);
    if (!out) return NULL;
    unsigned int bits = 0;
    int count = 0;
    *size = 0;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = s[i];
        int value = c >= 'A' && c <= 'Z' ? c - 'A' :
            c >= 'a' && c <= 'z' ? c - 'a' + 26 :
            c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (c == '=') break;
        if (value < 0) { free(out); return NULL; }
        bits = (bits << 6) | (unsigned)value; count += 6;
        if (count >= 8) { count -= 8; out[(*size)++] = (bits >> count) & 255; }
    }
    return out;
}

static void
reply(TerminalModel *m, const char *header, const char *message)
{
    if (number(header, 'q', 0) == 2 ||
        (number(header, 'q', 0) == 1 && !strcmp(message, "OK"))) return;
    char buffer[128];
    int n = snprintf(buffer, sizeof(buffer), "\033_Gi=%d;%s\033\\",
        number(header, 'i', 0), message);
    m->output(buffer, n, m->output_user);
}

static void
kitty_complete(TerminalModel *m, const char *header, const char *payload, size_t size)
{
    int action = letter(header, 'a', 't');
    unsigned int id = number(header, 'i', 0);
    if (action == 'd') {
        TerminalImage **link = &m->images;
        while (*link) {
            TerminalImage *image = *link;
            if (!id || image->id == id) {
                *link = image->next; free(image->rgba); free(image);
            } else link = &image->next;
        }
        m->dirty = 1; return;
    }
    if (action == 'p') {
        for (TerminalImage *image = m->images; image; image = image->next)
            if (image->id == id) {
                VTermPos pos;
                vterm_state_get_cursorpos(vterm_obtain_state(m->vt), &pos);
                image->row = pos.row; image->col = pos.col; image->hidden = 0;
                image->columns = number(header, 'c', image->columns);
                image->rows = number(header, 'r', image->rows);
                m->dirty = 1; reply(m, header, "OK"); return;
            }
        reply(m, header, "ENOENT: image not found"); return;
    }
    if (letter(header, 't', 'd') != 'd') {
        reply(m, header, "ENOTSUP: use inline data"); return;
    }
    size_t bytes = 0;
    unsigned char *data = base64(payload, size, &bytes);
    if (!data) { reply(m, header, "EINVAL: invalid data"); return; }
    if (letter(header, 'o', 0) == 'z') {
        unsigned char *inflated = malloc(IMAGE_LIMIT);
        uLongf length = IMAGE_LIMIT;
        if (!inflated || uncompress(inflated, &length, data, bytes) != Z_OK) {
            free(inflated); free(data); reply(m, header, "EINVAL: compression"); return;
        }
        free(data); data = inflated; bytes = length;
    }
    int format = number(header, 'f', 32);
    int width = number(header, 's', 0), height = number(header, 'v', 0);
    TerminalImage *image = NULL;
    if (format == 100) {
        png_image png = {.version = PNG_IMAGE_VERSION};
        if (png_image_begin_read_from_memory(&png, data, bytes)) {
            png.format = PNG_FORMAT_RGBA;
            if (png.width <= 4096 && png.height <= 4096 &&
                (size_t)png.width * png.height <= PIXEL_LIMIT) {
                unsigned char *rgba = malloc(PNG_IMAGE_SIZE(png));
                if (rgba && png_image_finish_read(&png, NULL, rgba, 0, NULL)) {
                    image = image_new(m, png.width, png.height);
                    if (image) memcpy(image->rgba, rgba, PNG_IMAGE_SIZE(png));
                }
                free(rgba);
            }
            png_image_free(&png);
        }
    } else if ((format == 24 || format == 32) && width > 0 && height > 0 &&
               width <= 4096 && height <= 4096 &&
               (size_t)width * height * (format / 8) == bytes) {
        image = image_new(m, width, height);
        if (image) for (size_t i = 0; i < (size_t)width * height; i++) {
            memcpy(image->rgba + 4*i, data + i * (format / 8), 3);
            image->rgba[4*i+3] = format == 32 ? data[4*i+3] : 255;
        }
    }
    free(data);
    if (!image) { reply(m, header, "EINVAL: image size or format"); return; }
    image->id = id;
    image->columns = number(header, 'c', 0);
    image->rows = number(header, 'r', 0);
    image->hidden = action == 't' || action == 'q';
    reply(m, header, "OK");
}

void
terminal_image_sequence(TerminalModel *m, const char *s, size_t length)
{
    if (s[1] == 'P') { sixel(m, s, length); return; }
    if (length < 6 || s[2] != 'G') return;
    const char *separator = memchr(s + 3, ';', length - 5);
    if (!separator) separator = s + length - 2;
    size_t header_size = separator - s - 3;
    if (header_size > 1024) return;
    char header[1025];
    memcpy(header, s + 3, header_size); header[header_size] = 0;
    const char *payload = separator < s + length - 2 ? separator + 1 : separator;
    size_t size = s + length - 2 - payload;
    if (!m->kitty_header) m->kitty_header = strdup(header);
    if (!m->kitty_header) return;
    if (m->kitty_length + size > IMAGE_LIMIT) {
        free(m->kitty_data); free(m->kitty_header);
        m->kitty_data = m->kitty_header = NULL; m->kitty_length = 0; return;
    }
    char *data = realloc(m->kitty_data, m->kitty_length + size + 1);
    if (!data) return;
    m->kitty_data = data;
    memcpy(data + m->kitty_length, payload, size); m->kitty_length += size;
    if (number(header, 'm', 0)) return;
    kitty_complete(m, m->kitty_header, m->kitty_data, m->kitty_length);
    free(m->kitty_data); free(m->kitty_header);
    m->kitty_data = m->kitty_header = NULL; m->kitty_length = 0;
}
