/* UTF-8 panel editing with byte offsets at the public API boundary.
 * Cursor steps include European combining accents with their base letter.
 */
#include "p_utf8.h"
#include "../../olgx/ol_utf8.h"
#include <xview_private/pf_text_.h>
#include <string.h>

int
panel_utf8_printable(const char *text, int len)
{
    uint32_t cp;
    int i = 0, n;
    while (i < len) {
        n = ol_utf8_decode(text + i, len - i, &cp);
        if (!n || cp < 32 || (cp >= 127 && cp <= 159)) return 0;
        i += n;
    }
    return 1;
}

int
panel_utf8_terminator(const char *terminators, const char *text)
{
    uint32_t first, cp;
    size_t len = strlen(terminators), pos = 0;
    int n;
    if (!ol_utf8_decode(text, strlen(text), &first)) return 0;
    while (pos < len) {
        n = ol_utf8_decode(terminators + pos, len - pos, &cp);
        if (!n) return 0;
        if (cp == first) return 1;
        pos += n;
    }
    return 0;
}

int
panel_utf8_insert(Item_info *ip, const char *text)
{
    Text_info *dp = TEXT_FROM_ITEM(ip);
    int len = strlen(dp->value), count = strlen(text);
    int pos = ol_utf8_floor(dp->value, dp->caret_position);
    if (!panel_utf8_printable(text, count) ||
        count > dp->stored_length - len) return 0;
    memmove(dp->value + pos + count, dp->value + pos, len - pos + 1);
    memcpy(dp->value + pos, text, count);
    memcpy(dp->undo_buffer, text, count + 1);
    dp->undo_direction = DELETE;
    dp->caret_position = pos + count;
    /* Insertion before an existing combining accent joins the cluster. */
    if (ol_utf8_floor(dp->value, dp->caret_position) != dp->caret_position) {
        dp->caret_position = ol_utf8_next(dp->value, pos);
        /* The legacy undo representation has no independent byte offset. */
        dp->undo_direction = INVALID;
    }
    return 1;
}

int
panel_utf8_delete(Item_info *ip, int backward)
{
    Text_info *dp = TEXT_FROM_ITEM(ip);
    int len = strlen(dp->value);
    int pos = ol_utf8_floor(dp->value, dp->caret_position);
    int start = backward ? ol_utf8_prev(dp->value, pos) : pos;
    int end = backward ? pos : ol_utf8_next(dp->value, pos);
    if (start == end) return 0;
    memcpy(dp->undo_buffer, dp->value + start, end - start);
    dp->undo_buffer[end - start] = 0;
    dp->undo_direction = INSERT;
    memmove(dp->value + start, dp->value + end, len - end + 1);
    dp->caret_position = start;
    return 1;
}

static int
text_width(Item_info *ip, int first, int end)
{
    Text_info *dp = TEXT_FROM_ITEM(ip);
    if (dp->mask) {
        int count = 0, i;
        for (i = first; i < end; i = ol_utf8_next(dp->value, i)) count++;
        return count * xv_pf_textwidth(1, ip->value_font, &dp->mask).x;
    }
    return xv_pf_textwidth(end - first, ip->value_font, dp->value + first).x;
}

void
panel_utf8_layout(Item_info *ip, int shift, int follow)
{
    Text_info *dp = TEXT_FROM_ITEM(ip);
    int len = strlen(dp->value), first, end, next, width;
    dp->caret_position = ol_utf8_floor(dp->value, dp->caret_position);
    first = ol_utf8_floor(dp->value, dp->first_char);
    if (shift < 0) first = ol_utf8_prev(dp->value, first);
    if (shift > 0) first = ol_utf8_next(dp->value, first);
    if (text_width(ip, 0, len) <= ip->value_rect.r_width) first = 0;
    if (follow && dp->caret_position < first) first = dp->caret_position;
    for (;;) {
        width = ip->value_rect.r_width - (first ? dp->scroll_btn_width : 0);
        if (text_width(ip, first, len) > width) width -= dp->scroll_btn_width;
        end = first;
        while (end < len) {
            next = ol_utf8_next(dp->value, end);
            if (text_width(ip, first, next) > width) break;
            end = next;
        }
        if (!follow || dp->caret_position <= end || first >= len) break;
        first = ol_utf8_next(dp->value, first);
    }
    dp->first_char = first;
    dp->last_char = end - 1;
    dp->value_offset = text_width(ip, first, end);
    if (dp->caret_position < first) dp->caret_position = first;
    if (dp->caret_position > end) dp->caret_position = end;
    dp->caret_offset = text_width(ip, first, dp->caret_position);
    dp->text_rect = ip->value_rect;
    if (first) {
        dp->text_rect.r_left += dp->scroll_btn_width;
        dp->text_rect.r_width -= dp->scroll_btn_width;
    }
    if (end < len) dp->text_rect.r_width -= dp->scroll_btn_width;
}

void
panel_utf8_selection(Text_info *dp, int rank)
{
    int last = dp->seln_last[rank];
    dp->seln_first[rank] = ol_utf8_floor(dp->value, dp->seln_first[rank]);
    if (last >= dp->seln_first[rank])
        dp->seln_last[rank] = ol_utf8_next(dp->value,
                                         ol_utf8_floor(dp->value, last)) - 1;
}
