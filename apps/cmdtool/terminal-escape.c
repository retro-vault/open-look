/* Streaming extensions around libvterm: visual SGR attributes, OSC 8, inline
 * image framing and emoji clusters. Every parser buffer has a fixed limit. */
#define _POSIX_C_SOURCE 200809L
#include "terminal-model.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum { SEQUENCE_LIMIT = 8 * 1024 * 1024 };

static void
sgr(TerminalModel *m, const char *s, size_t length)
{
    if (length > 1024) return;
    char copy[1025], output[2048] = "\033[";
    memcpy(copy, s + 2, length - 3);
    copy[length - 3] = 0;
    char *parts[128];
    int count = 0;
    for (char *p = copy; p && count < 128; ) {
        parts[count++] = p;
        p = strchr(p, ';');
        if (p) *p++ = 0;
    }
    if (!count) parts[count++] = "0";
    for (int i = 0; i < count; i++) {
        int code = atoi(parts[i]);
        const char *emit = parts[i];
        if (!code) {
            unsigned short link = m->pen.link;
            memset(&m->pen, 0, sizeof(m->pen));
            m->pen.link = link;
        } else if (code == 2) { m->pen.dim = 1; emit = NULL; }
        else if (code == 22) m->pen.dim = 0;
        else if (code == 53) { m->pen.overline = 1; emit = NULL; }
        else if (code == 55) { m->pen.overline = 0; emit = NULL; }
        else if (code == 4 || code == 21 || code == 24) {
            char *colon = strchr(parts[i], ':');
            m->pen.underline = colon ? atoi(colon + 1) :
                code == 21 ? 2 : code == 24 ? 0 : 1;
            if (m->pen.underline > 5) m->pen.underline = 1;
            emit = m->pen.underline ? "4" : "24";
        } else if (code == 59) { m->pen.underline_color = 0; emit = NULL; }
        else if (code == 58) {
            int values[8], n = 0;
            char *colon = strchr(parts[i], ':');
            if (colon) {
                char *cs;
                for (char *p = strtok_r(colon + 1, ":", &cs); p && n < 8;
                     p = strtok_r(NULL, ":", &cs)) values[n++] = atoi(p);
            } else if (i + 1 < count) {
                values[n++] = atoi(parts[++i]);
                int wanted = values[0] == 2 ? 3 : 1;
                while (wanted-- && i + 1 < count) values[n++] = atoi(parts[++i]);
            }
            if (n >= 4 && values[0] == 2) {
                vterm_color_rgb(&m->pen.line_color, values[n-3], values[n-2], values[n-1]);
                m->pen.underline_color = 1;
            } else if (n == 2 && values[0] == 5) {
                vterm_color_indexed(&m->pen.line_color, values[1]);
                m->pen.underline_color = 1;
            }
            emit = NULL;
        } else if ((code == 38 || code == 48) && !strchr(parts[i], ':') && i + 1 < count) {
            /* Preserve color parameters as a group: their values are not SGR
             * operations (e.g. red=2 must not enable dim text). */
            int mode = atoi(parts[i + 1]);
            int extra = mode == 2 ? 4 : mode == 5 ? 2 : 0;
            strncat(output, parts[i], sizeof(output) - strlen(output) - 1);
            while (extra-- && i + 1 < count) {
                strncat(output, ";", sizeof(output) - strlen(output) - 1);
                strncat(output, parts[++i], sizeof(output) - strlen(output) - 1);
            }
            emit = NULL;
            strncat(output, ";", sizeof(output) - strlen(output) - 1);
        }
        if (emit) {
            strncat(output, emit, sizeof(output) - strlen(output) - 1);
            strncat(output, ";", sizeof(output) - strlen(output) - 1);
        }
    }
    size_t used = strlen(output);
    if (used > 2) { output[used - 1] = 'm'; terminal_engine_feed(m, output, used); }
}

static void
hyperlink(TerminalModel *m, const char *s, size_t length)
{
    const char *url = memchr(s + 4, ';', length - 4);
    m->pen.link = 0;
    if (!url) return;
    url++;
    size_t end = length - (s[length - 1] == '\a' ? 1 : 2);
    size_t size = end - (size_t)(url - s);
    if (!size || size > 4096) return;
    for (size_t i = 0; i < size; i++) if ((unsigned char)url[i] < 32) return;
    for (unsigned int i = 0; i < m->link_count; i++)
        if (strlen(m->links[i]) == size && !memcmp(m->links[i], url, size)) {
            m->pen.link = i + 1; return;
        }
    if (m->link_count == 1024) return;
    char *copy = malloc(size + 1);
    if (!copy) return;
    memcpy(copy, url, size); copy[size] = 0;
    m->links[m->link_count++] = copy;
    m->pen.link = m->link_count;
}

static void
sequence(TerminalModel *m)
{
    const char *s = m->sequence;
    size_t n = m->sequence_length;
    m->anchor_valid = m->join_next = m->regional = 0;
    m->writing = 1;
    if ((n == 2 && s[1] == '7') || (n == 3 && !memcmp(s,"\033[s",3)))
        m->saved_pen = m->pen;
    if ((n == 2 && s[1] == '8') || (n == 3 && !memcmp(s,"\033[u",3)))
        m->pen = m->saved_pen;
    if (n == 2 && s[1] == 'c') {
        memset(&m->pen, 0, sizeof(m->pen));
        terminal_images_clear(m);
    }
    if (n >= 3 && s[1] == '[' && s[n - 1] == 'm') sgr(m, s, n);
    else if (n == 4 && !memcmp(s, "\033[>q", 4)) {
        static const char reply[] = "\033P>|OpenLook Cmdtool 1.0\033\\";
        m->output(reply, sizeof(reply) - 1, m->output_user);
    } else if (n >= 5 && !memcmp(s, "\033]8;", 4)) hyperlink(m, s, n);
    else if (n >= 4 && s[1] == '_') terminal_image_sequence(m, s, n);
    else if (n >= 4 && s[1] == 'P') {
        size_t final = 2;
        while (final < n && ((s[final] >= '0' && s[final] <= '9') || s[final] == ';')) final++;
        if (final < n && s[final] == 'q') terminal_image_sequence(m, s, n);
        else terminal_engine_feed(m, s, n);
    }
    else {
        if (n >= 3 && s[1] == '[' && (s[n-1] == 'J' || s[n-1] == 'K')) {
            VTermPos p;
            vterm_state_get_cursorpos(vterm_obtain_state(m->vt), &p);
            int mode = atoi(s + 2);
            TerminalImage **link = &m->images;
            while (*link) {
                TerminalImage *image = *link;
                int clear = s[n-1] == 'J' ?
                    (mode >= 2 || (mode == 0 && (image->row > p.row ||
                     (image->row == p.row && image->col >= p.col))) ||
                     (mode == 1 && image->row <= p.row)) : image->row == p.row;
                if (clear) { *link = image->next; free(image->rgba); free(image); }
                else link = &image->next;
            }
            if (s[n-1] == 'J' && mode == 3) terminal_model_clear_history(m);
        }
        terminal_engine_feed(m, s, n);
    }
}

static void
character(TerminalModel *m, const unsigned char *bytes, int length, uint32_t code)
{
    int regional = code >= 0x1f1e6 && code <= 0x1f1ff;
    int extension = code == 0x200d || code == 0xfe0f ||
        (code >= 0x1f3fb && code <= 0x1f3ff) || m->join_next ||
        (regional && m->regional);
    if (extension && m->anchor_valid && m->anchor.row < m->rows &&
        m->anchor.col < m->columns) {
        TerminalExtra *e = &m->extras[m->anchor.row * m->columns + m->anchor.col];
        size_t used = strlen(e->grapheme);
        if (used + (size_t)length < sizeof(e->grapheme)) {
            memcpy(e->grapheme + used, bytes, length);
            e->grapheme[used + length] = 0;
        }
        m->join_next = code == 0x200d;
        m->regional = 0;
        m->dirty = 1;
        return;
    }
    m->anchor_valid = m->join_next = 0;
    m->regional = regional;
    int emoji = code >= 0x1f000 && code <= 0x1faff;
    if (emoji) {
        memcpy(m->pen.grapheme, bytes, length);
        m->pen.grapheme[length] = 0;
    }
    m->writing = 1;
    /* Regional indicators individually have width one in old Unicode tables;
     * reserve the two cells of the complete flag from the first indicator. */
    if (regional) terminal_engine_feed(m, "\xf0\x9f\x98\x80", 4);
    else terminal_engine_feed(m, (const char *)bytes, length);
    m->pen.grapheme[0] = 0;
}

void
terminal_extended_feed(TerminalModel *m, const char *data, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        unsigned char c = data[i];
        if (m->parser && (c == 0x18 || c == 0x1a)) {
            m->parser = 0; m->sequence_length = 0; continue;
        }
        if ((m->parser == 2 || m->parser == 4) && c == 27) {
            m->parser = 0; m->sequence_length = 0;
        }
        if (!m->parser && c != 27) {
            if (!m->utf8_length && c < 128) {
                character(m, &c, 1, c);
                continue;
            }
            if (!m->utf8_length && (c < 0xc2 || c > 0xf4)) continue;
            if (m->utf8_length && (c & 0xc0) != 0x80) {
                m->utf8_length = 0; i--; continue;
            }
            m->utf8[m->utf8_length++] = c;
            int expected = m->utf8[0] < 0xe0 ? 2 : m->utf8[0] < 0xf0 ? 3 : 4;
            if (m->utf8_length == expected) {
                uint32_t code = m->utf8[0] & (expected == 2 ? 31 : expected == 3 ? 15 : 7);
                for (int j = 1; j < expected; j++) code = (code << 6) | (m->utf8[j] & 63);
                if (code <= 0x10ffff && !(code >= 0xd800 && code <= 0xdfff) &&
                    code >= (expected == 2 ? 0x80u : expected == 3 ? 0x800u : 0x10000u))
                    character(m, m->utf8, expected, code);
                m->utf8_length = 0;
            }
            continue;
        }
        if (!m->parser) {
            m->parser = 1; m->sequence_length = 0;
            m->discarded = m->string_escape = m->utf8_length = 0;
        }
        if (m->sequence_length == m->sequence_capacity && !m->discarded) {
            size_t capacity = m->sequence_capacity ? m->sequence_capacity * 2 : 256;
            char *next = capacity <= SEQUENCE_LIMIT ? realloc(m->sequence, capacity) : NULL;
            if (!next) m->discarded = 1;
            else { m->sequence = next; m->sequence_capacity = capacity; }
        }
        if (!m->discarded) m->sequence[m->sequence_length++] = c;
        if (m->parser == 1 && m->sequence_length == 1) continue;
        if (m->parser == 1) {
            if (c == '[') { m->parser = 2; continue; }
            if (c == ']' || c == 'P' || c == '_') { m->parser = 3; continue; }
            if (c >= 0x20 && c <= 0x2f) { m->parser = 4; continue; }
        } else if (m->parser == 2 || m->parser == 4) {
            if (c < 0x30 || (m->parser == 2 && c < 0x40) || c > 0x7e) continue;
        } else if (m->parser == 3) {
            if (c != '\a' && !(m->string_escape && c == '\\')) {
                m->string_escape = c == 27; continue;
            }
        }
        if (!m->discarded) sequence(m);
        m->parser = 0;
    }
}
