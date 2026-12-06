/* Private panel helpers; positions and storage limits remain byte counts. */
#ifndef P_UTF8_H
#define P_UTF8_H
#include <xview_private/panel_impl.h>
int panel_utf8_printable(const char *text, int len);
int panel_utf8_terminator(const char *terminators, const char *text);
int panel_utf8_insert(Item_info *ip, const char *text);
int panel_utf8_delete(Item_info *ip, int backward);
void panel_utf8_layout(Item_info *ip, int shift, int follow);
void panel_utf8_selection(Text_info *dp, int rank);
#endif
