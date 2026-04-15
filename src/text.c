#include "text.h"

#include <ctype.h>
#include <errno.h>
#include <glib.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

int parse_blanklines_opt(const char *s) {
    char *end = NULL;
    long v;

    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v <= 0 || v > INT_MAX) {
        return -1;
    }
    return (int)v;
}

static char *xstrdup_local(const char *s) {
    size_t n = strlen(s) + 1;
    char *out = malloc(n);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, s, n);
    return out;
}

void free_items(GList *items) {
    g_list_free_full(items, free);
}

static int items_push(GList **items, char *item) {
    *items = g_list_append(*items, item);
    return 1;
}

static int is_blank_line(const char *line) {
    while (*line != '\0') {
        if (*line != '\n' && *line != '\r' && !isspace((unsigned char)*line)) {
            return 0;
        }
        line++;
    }
    return 1;
}

static int ensure_buf(char **buf, size_t *cap, size_t need) {
    size_t new_cap = *cap;
    char *new_buf;

    if (need <= *cap) {
        return 1;
    }
    if (new_cap == 0) {
        new_cap = 256;
    }
    while (new_cap < need) {
        new_cap *= 2;
    }
    new_buf = realloc(*buf, new_cap);
    if (new_buf == NULL) {
        return 0;
    }
    *buf = new_buf;
    *cap = new_cap;
    return 1;
}

static int append_bytes(char **buf, size_t *len, size_t *cap, const char *src, size_t n) {
    if (!ensure_buf(buf, cap, *len + n + 1)) {
        return 0;
    }
    memcpy(*buf + *len, src, n);
    *len += n;
    (*buf)[*len] = '\0';
    return 1;
}

static int append_char(char **buf, size_t *len, size_t *cap, char c) {
    if (!ensure_buf(buf, cap, *len + 2)) {
        return 0;
    }
    (*buf)[(*len)++] = c;
    (*buf)[*len] = '\0';
    return 1;
}

static char *trim_copy(const char *s) {
    const char *start = s;
    const char *end = s + strlen(s);
    size_t n;
    char *out;

    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }
    while (end > start && isspace((unsigned char)*(end - 1))) {
        end--;
    }
    n = (size_t)(end - start);
    out = malloc(n + 1);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, start, n);
    out[n] = '\0';
    return out;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static char *decode_c_escapes(const char *s) {
    size_t n = strlen(s);
    char *out = malloc(n + 1);
    size_t i = 0, j = 0;
    if (out == NULL) {
        return NULL;
    }

    while (i < n) {
        if (s[i] != '\\' || i + 1 >= n) {
            out[j++] = s[i++];
            continue;
        }

        i++;
        switch (s[i]) {
        case 'n':
            out[j++] = '\n';
            i++;
            break;
        case 'r':
            out[j++] = '\r';
            i++;
            break;
        case 't':
            out[j++] = '\t';
            i++;
            break;
        case 'v':
            out[j++] = '\v';
            i++;
            break;
        case 'f':
            out[j++] = '\f';
            i++;
            break;
        case 'a':
            out[j++] = '\a';
            i++;
            break;
        case 'b':
            out[j++] = '\b';
            i++;
            break;
        case '\\':
            out[j++] = '\\';
            i++;
            break;
        case '"':
            out[j++] = '"';
            i++;
            break;
        case '\'':
            out[j++] = '\'';
            i++;
            break;
        case 'x': {
            int h1, h2;
            if (i + 2 < n && (h1 = hex_val(s[i + 1])) >= 0 && (h2 = hex_val(s[i + 2])) >= 0) {
                out[j++] = (char)((h1 << 4) | h2);
                i += 3;
            } else {
                out[j++] = 'x';
                i++;
            }
            break;
        }
        default:
            if (s[i] >= '0' && s[i] <= '7') {
                int val = 0;
                int count = 0;
                while (i < n && s[i] >= '0' && s[i] <= '7' && count < 3) {
                    val = (val * 8) + (s[i] - '0');
                    i++;
                    count++;
                }
                out[j++] = (char)val;
            } else {
                out[j++] = s[i++];
            }
            break;
        }
    }
    out[j] = '\0';
    return out;
}

static char *preprocess_item(const char *raw, int do_preprocess) {
    char *trimmed;
    char *decoded;
    if (!do_preprocess) {
        return xstrdup_local(raw);
    }
    trimmed = trim_copy(raw);
    if (trimmed == NULL) {
        return NULL;
    }
    decoded = decode_c_escapes(trimmed);
    free(trimmed);
    return decoded;
}

static int finalize_item(GList **items, const char *raw, int do_preprocess) {
    char *item = preprocess_item(raw, do_preprocess);
    if (item == NULL) {
        return 0;
    }
    if (item[0] == '\0') {
        free(item);
        return 1;
    }
    if (!items_push(items, item)) {
        free(item);
        return 0;
    }
    return 1;
}

static int parse_markdown_item_line(const char *line, const char **text_start, size_t *text_len) {
    const char *p = line;
    const char *end;

    while (*p == ' ' || *p == '\t') {
        p++;
    }

    if (*p == '-' || *p == '*') {
        p++;
    } else if (isdigit((unsigned char)*p)) {
        while (isdigit((unsigned char)*p)) {
            p++;
        }
        if (*p != '.') {
            return 0;
        }
        p++;
    } else {
        return 0;
    }

    while (*p == ' ' || *p == '\t') {
        p++;
    }

    if (p[0] == '[' && (p[1] == ' ' || p[1] == 'x' || p[1] == 'X') && p[2] == ']') {
        p += 3;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
    }

    end = p + strlen(p);
    while (end > p && (end[-1] == '\n' || end[-1] == '\r')) {
        end--;
    }

    *text_start = p;
    *text_len = (size_t)(end - p);
    return 1;
}

GList *parse_chunks(const char *buf, int blanklines, int do_preprocess) {
    char *chunk = NULL;
    size_t chunk_len = 0, chunk_cap = 0;
    GList *items = NULL;
    int blank_run = 0;
    int ok = 1;
    const char *p = buf;

    while (*p != '\0') {
        const char *line_start = p;
        char *line;
        size_t nread;

        while (*p != '\0' && *p != '\n') {
            p++;
        }
        if (*p == '\n') {
            p++;
        }
        nread = (size_t)(p - line_start);
        line = malloc(nread + 1);
        if (line == NULL) {
            ok = 0;
            break;
        }
        memcpy(line, line_start, nread);
        line[nread] = '\0';

        if (nread > 0 && is_blank_line(line)) {
            free(line);
            blank_run++;
            if (blank_run >= blanklines) {
                if (!finalize_item(&items, chunk != NULL ? chunk : "", do_preprocess)) {
                    ok = 0;
                    break;
                }
                chunk_len = 0;
                if (chunk != NULL) {
                    chunk[0] = '\0';
                }
                blank_run = 0;
            }
            continue;
        }

        while (blank_run > 0) {
            if (!append_char(&chunk, &chunk_len, &chunk_cap, '\n')) {
                ok = 0;
                break;
            }
            blank_run--;
        }
        if (!ok) {
            free(line);
            break;
        }

        if (!append_bytes(&chunk, &chunk_len, &chunk_cap, line, nread)) {
            free(line);
            ok = 0;
            break;
        }
        free(line);
    }

    if (ok && (chunk_len > 0 || blank_run > 0)) {
        ok = finalize_item(&items, chunk != NULL ? chunk : "", do_preprocess);
    }

    free(chunk);
    if (!ok) {
        free_items(items);
        return NULL;
    }
    return items;
}

GList *parse_markdown(const char *buf, int do_preprocess) {
    GList *items = NULL;
    int ok = 1;
    const char *p = buf;

    while (*p != '\0') {
        const char *start;
        const char *line_start = p;
        size_t len;
        char *raw;
        char *line;
        size_t line_len;

        while (*p != '\0' && *p != '\n') {
            p++;
        }
        if (*p == '\n') {
            p++;
        }
        line_len = (size_t)(p - line_start);
        line = malloc(line_len + 1);
        if (line == NULL) {
            ok = 0;
            break;
        }
        memcpy(line, line_start, line_len);
        line[line_len] = '\0';

        if (!parse_markdown_item_line(line, &start, &len)) {
            free(line);
            continue;
        }

        raw = malloc(len + 1);
        if (raw == NULL) {
            free(line);
            ok = 0;
            break;
        }
        memcpy(raw, start, len);
        raw[len] = '\0';
        free(line);

        if (!finalize_item(&items, raw, do_preprocess)) {
            free(raw);
            ok = 0;
            break;
        }
        free(raw);
    }

    if (!ok) {
        free_items(items);
        return NULL;
    }
    return items;
}

static const char *skip_ws(const char *p) {
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static const char *scan_json_string(const char *p) {
    p++;
    while (*p != '\0') {
        if (*p == '\\' && p[1] != '\0') {
            p += 2;
            continue;
        }
        if (*p == '"') {
            return p + 1;
        }
        p++;
    }
    return NULL;
}

static const char *scan_json_value(const char *p);

static const char *scan_json_compound(const char *p, char open_ch, char close_ch) {
    int depth = 1;
    p++;
    while (*p != '\0') {
        if (*p == '"') {
            p = scan_json_string(p);
            if (p == NULL) {
                return NULL;
            }
            continue;
        }
        if (*p == open_ch) {
            depth++;
        } else if (*p == close_ch) {
            depth--;
            if (depth == 0) {
                return p + 1;
            }
        }
        p++;
    }
    return NULL;
}

static const char *scan_json_primitive(const char *p) {
    while (*p != '\0' && !strchr(",}] \t\r\n", *p)) {
        p++;
    }
    return p;
}

static const char *scan_json_value(const char *p) {
    p = skip_ws(p);
    if (*p == '"') {
        return scan_json_string(p);
    }
    if (*p == '{') {
        return scan_json_compound(p, '{', '}');
    }
    if (*p == '[') {
        return scan_json_compound(p, '[', ']');
    }
    if (*p == '\0') {
        return NULL;
    }
    return scan_json_primitive(p);
}

static int push_json_value_text(GList **items, const char *start, const char *end) {
    const char *s = start;
    const char *e = end;
    char *raw;
    while (s < e && isspace((unsigned char)*s)) {
        s++;
    }
    while (e > s && isspace((unsigned char)e[-1])) {
        e--;
    }
    raw = malloc((size_t)(e - s) + 1);
    if (raw == NULL) {
        return 0;
    }
    memcpy(raw, s, (size_t)(e - s));
    raw[e - s] = '\0';
    if (!items_push(items, raw)) {
        free(raw);
        return 0;
    }
    return 1;
}

GList *parse_json(const char *buf) {
    const char *p = skip_ws(buf);
    GList *items = NULL;

    if (*p == '[') {
        p++;
        for (;;) {
            const char *vstart;
            const char *vend;
            p = skip_ws(p);
            if (*p == ']') {
                p++;
                break;
            }
            vstart = p;
            vend = scan_json_value(p);
            if (vend == NULL) {
                free_items(items);
                return NULL;
            }
            if (!push_json_value_text(&items, vstart, vend)) {
                free_items(items);
                return NULL;
            }
            p = skip_ws(vend);
            if (*p == ',') {
                p++;
                continue;
            }
            if (*p == ']') {
                p++;
                break;
            }
            free_items(items);
            return NULL;
        }
    } else if (*p == '{') {
        p++;
        for (;;) {
            const char *k_end;
            const char *vstart;
            const char *vend;
            p = skip_ws(p);
            if (*p == '}') {
                p++;
                break;
            }
            if (*p != '"') {
                free_items(items);
                return NULL;
            }
            k_end = scan_json_string(p);
            if (k_end == NULL) {
                free_items(items);
                return NULL;
            }
            p = skip_ws(k_end);
            if (*p != ':') {
                free_items(items);
                return NULL;
            }
            p = skip_ws(p + 1);
            vstart = p;
            vend = scan_json_value(p);
            if (vend == NULL) {
                free_items(items);
                return NULL;
            }
            if (!push_json_value_text(&items, vstart, vend)) {
                free_items(items);
                return NULL;
            }
            p = skip_ws(vend);
            if (*p == ',') {
                p++;
                continue;
            }
            if (*p == '}') {
                p++;
                break;
            }
            free_items(items);
            return NULL;
        }
    } else {
        return NULL;
    }

    return items;
}

GList *parse_expr_items(const char **argv, size_t argc, int do_preprocess) {
    GList *items = NULL;
    size_t i;
    for (i = 0; i < argc; i++) {
        if (!finalize_item(&items, argv[i], do_preprocess)) {
            free_items(items);
            return NULL;
        }
    }
    return items;
}
