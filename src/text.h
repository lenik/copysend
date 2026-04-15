#ifndef COPYSEND_TEXT_H
#define COPYSEND_TEXT_H

#include <glib.h>

int parse_blanklines_opt(const char *s);
void free_items(GList *items);
GList *parse_chunks(const char *buf, int blanklines, int do_preprocess);
GList *parse_markdown(const char *buf, int do_preprocess);
GList *parse_json(const char *buf);
GList *parse_expr_items(const char **argv, size_t argc, int do_preprocess);

#endif
