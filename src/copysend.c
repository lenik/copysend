/*
 * Copyright (C) 2026 Lenik <copysend@bodz.net>
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */

#define _POSIX_C_SOURCE 200809L

#include "copysend.h"
#include "config.h"
#include "notify.h"
#include "text.h"

#include <bas/locale/i18n.h>
#include <bas/log/deflog.h>
#include <bas/proc/env.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>

#include <getopt.h>
#include <glib.h>
#include <libintl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define _(s) gettext(s)
#define TEXT_DOMAIN "copysend"

define_logger();

enum { OPT_VERSION = 256 };

typedef enum {
    CLEAR_RECOVER = 0,
    CLEAR_CANCEL,
    CLEAR_IGNORE,
} selection_clear_mode_t;

static int parse_timeout_opt(const char *s) {
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || v < 0 || v > INT_MAX) {
        return -1;
    }
    return (int)v;
}

static unsigned long long monotonic_millis(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return ((unsigned long long)ts.tv_sec * 1000ULL) + ((unsigned long long)ts.tv_nsec / 1000000ULL);
}

static char *read_stdin_to_buffer(void) {
    size_t cap = 4096;
    size_t len = 0;
    char *buf = malloc(cap);
    int ch;

    if (buf == NULL) {
        return NULL;
    }

    while ((ch = fgetc(stdin)) != EOF) {
        if (len + 1 >= cap) {
            size_t new_cap = cap * 2;
            char *new_buf = realloc(buf, new_cap);
            if (new_buf == NULL) {
                free(buf);
                return NULL;
            }
            buf = new_buf;
            cap = new_cap;
        }
        buf[len++] = (char)ch;
    }
    buf[len] = '\0';
    return buf;
}

static char *read_file_to_buffer(const char *path) {
    FILE *fp = fopen(path, "rb");
    size_t cap = 4096;
    size_t len = 0;
    char *buf = NULL;
    int ch;

    if (fp == NULL) {
        return NULL;
    }
    buf = malloc(cap);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    while ((ch = fgetc(fp)) != EOF) {
        if (len + 1 >= cap) {
            size_t new_cap = cap * 2;
            char *new_buf = realloc(buf, new_cap);
            if (new_buf == NULL) {
                free(buf);
                fclose(fp);
                return NULL;
            }
            buf = new_buf;
            cap = new_cap;
        }
        buf[len++] = (char)ch;
    }
    if (ferror(fp)) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    buf[len] = '\0';
    return buf;
}

static int str_ends_with(const char *s, const char *suffix) {
    size_t s_len = strlen(s);
    size_t x_len = strlen(suffix);
    if (x_len > s_len) {
        return 0;
    }
    return strcmp(s + (s_len - x_len), suffix) == 0;
}

static int claim_clipboard(Display *display, Atom clipboard, Window window) {
    XSetSelectionOwner(display, clipboard, window, CurrentTime);
    XFlush(display);
    if (XGetSelectionOwner(display, clipboard) != window) {
        logerror_fmt("%s", _("failed to become clipboard owner."));
        return 0;
    }
    return 1;
}

static int ci_contains(const char *haystack, const char *needle) {
    size_t i, j;
    size_t hlen = strlen(haystack);
    size_t nlen = strlen(needle);
    if (nlen == 0 || nlen > hlen) {
        return 0;
    }
    for (i = 0; i + nlen <= hlen; i++) {
        for (j = 0; j < nlen; j++) {
            char hc = haystack[i + j];
            char nc = needle[j];
            if (hc >= 'A' && hc <= 'Z') {
                hc = (char)(hc - 'A' + 'a');
            }
            if (nc >= 'A' && nc <= 'Z') {
                nc = (char)(nc - 'A' + 'a');
            }
            if (hc != nc) {
                break;
            }
        }
        if (j == nlen) {
            return 1;
        }
    }
    return 0;
}

static int is_clipboard_manager_requestor(Display *display, Window requestor) {
    XClassHint class_hint;
    const char *needles[] = {"clip", "copyq", "parcellite", "klipper", "gpaste", "greenclip"};
    size_t i;
    int is_manager = 0;

    memset(&class_hint, 0, sizeof(class_hint));
    if (XGetClassHint(display, requestor, &class_hint) == 0) {
        return 0;
    }

    for (i = 0; i < sizeof(needles) / sizeof(needles[0]); i++) {
        if ((class_hint.res_name != NULL && ci_contains(class_hint.res_name, needles[i])) ||
            (class_hint.res_class != NULL && ci_contains(class_hint.res_class, needles[i]))) {
            is_manager = 1;
            break;
        }
    }

    if (class_hint.res_name != NULL) {
        XFree(class_hint.res_name);
    }
    if (class_hint.res_class != NULL) {
        XFree(class_hint.res_class);
    }
    return is_manager;
}

static int key_is_pressed(const char keymap[32], KeyCode keycode) {
    if (keycode == 0) {
        return 0;
    }
    return (keymap[keycode / 8] & (1 << (keycode % 8))) != 0;
}

static int is_paste_key_combo_pressed(Display *display) {
    char keymap[32];
    KeyCode ctrl_l = XKeysymToKeycode(display, XK_Control_L);
    KeyCode ctrl_r = XKeysymToKeycode(display, XK_Control_R);
    KeyCode shift_l = XKeysymToKeycode(display, XK_Shift_L);
    KeyCode shift_r = XKeysymToKeycode(display, XK_Shift_R);
    KeyCode key_v = XKeysymToKeycode(display, XK_V);
    KeyCode key_insert = XKeysymToKeycode(display, XK_Insert);
    int ctrl_pressed;
    int shift_pressed;

    XQueryKeymap(display, keymap);
    ctrl_pressed = key_is_pressed(keymap, ctrl_l) || key_is_pressed(keymap, ctrl_r);
    shift_pressed = key_is_pressed(keymap, shift_l) || key_is_pressed(keymap, shift_r);

    if (ctrl_pressed && key_is_pressed(keymap, key_v)) {
        return 1;
    }
    if (shift_pressed && key_is_pressed(keymap, key_insert)) {
        return 1;
    }
    return 0;
}

static void log_requestor_info(Display *display, Window requestor, Atom target, Time time) {
    XClassHint class_hint;
    char *window_name = NULL;
    const char *res_name = "";
    const char *res_class = "";

    memset(&class_hint, 0, sizeof(class_hint));
    if (XGetClassHint(display, requestor, &class_hint) != 0) {
        if (class_hint.res_name != NULL) {
            res_name = class_hint.res_name;
        }
        if (class_hint.res_class != NULL) {
            res_class = class_hint.res_class;
        }
    }

    (void)XFetchName(display, requestor, &window_name);
    logdebug_fmt(_("SelectionRequest reader: win=0x%lx target=%lu time=%lu class=%s/%s name=%s"),
                 (unsigned long)requestor, (unsigned long)target, (unsigned long)time, res_name,
                 res_class, window_name != NULL ? window_name : "");

    if (window_name != NULL) {
        XFree(window_name);
    }
    if (class_hint.res_name != NULL) {
        XFree(class_hint.res_name);
    }
    if (class_hint.res_class != NULL) {
        XFree(class_hint.res_class);
    }
}

static int send_selection(Display *display, XSelectionRequestEvent *req, const char *item,
                          Atom targets_atom, Atom utf8_string_atom, Atom text_atom) {
    XEvent reply;
    int sent_text = 0;
    int send_ok;
    memset(&reply, 0, sizeof(reply));

    reply.xselection.type = SelectionNotify;
    reply.xselection.display = display;
    reply.xselection.requestor = req->requestor;
    reply.xselection.selection = req->selection;
    reply.xselection.target = req->target;
    reply.xselection.time = req->time;
    reply.xselection.property = None;

    if (req->property != None) {
        if (req->target == targets_atom) {
            Atom supported[] = {targets_atom, utf8_string_atom, XA_STRING, text_atom};
            XChangeProperty(display, req->requestor, req->property, XA_ATOM, 32, PropModeReplace,
                            (unsigned char *)supported,
                            (int)(sizeof(supported) / sizeof(supported[0])));
            reply.xselection.property = req->property;
        } else if (req->target == utf8_string_atom || req->target == XA_STRING ||
                   req->target == text_atom) {
            XChangeProperty(display, req->requestor, req->property, req->target, 8, PropModeReplace,
                            (unsigned char *)item, (int)strlen(item));
            reply.xselection.property = req->property;
            sent_text = 1;
        }
    }

    send_ok = XSendEvent(display, req->requestor, False, 0, &reply);
    XFlush(display);
    if (send_ok == 0) {
        fputs(_("copysend: failed to send SelectionNotify event.\n"), stderr);
        return 0;
    }
    return sent_text;
}

static void flush_same_paste_requests(Display *display, Atom clipboard, const char *item,
                                      Atom targets_atom, Atom utf8_string_atom, Atom text_atom,
                                      const XSelectionRequestEvent *first_req) {
    for (;;) {
        XEvent peek;
        XSelectionRequestEvent *req;

        if (XPending(display) <= 0) {
            break;
        }
        XPeekEvent(display, &peek);
        if (peek.type != SelectionRequest) {
            break;
        }

        req = &peek.xselectionrequest;
        if (req->selection != clipboard || req->requestor != first_req->requestor ||
            req->time != first_req->time) {
            break;
        }

        XNextEvent(display, &peek);
        (void)send_selection(display, req, item, targets_atom, utf8_string_atom, text_atom);
    }
}

void usage(FILE *out) {
    fputs(_("Usage: copysend [OPTION]... [FILE]...\n"
            "Provide clipboard items from FILE args. With no FILE args, read items from stdin.\n"),
          out);
    fputs("\n", out);
    fputs("  -c, --cancel       ", out);
    fputs(_("quit on SelectionClear\n"), out);
    fputs("  -i, --ignore       ", out);
    fputs(_("ignore current item on SelectionClear\n"), out);
    fputs("  -n, --notify       ", out);
    fputs(_("send GUI notifications\n"), out);
    fputs("  -e                 ", out);
    fputs(_("treat remaining command-line args as text items\n"), out);
    fputs("  -d, --dump         ", out);
    fputs(_("dump parsed items and quit\n"), out);
    fputs("  -k, --key          ", out);
    fputs(_("enable key-triggered advance (Ctrl+V/Shift+Insert)\n"), out);
    fputs("  -s, --selection-request ", out);
    fputs(_("enable SelectionRequest-triggered advance\n"), out);
    fputs("  -b, --blanklines=N ", out);
    fputs(_("stdin separator: at least N blank lines (default: 1)\n"), out);
    fputs("  -w, --sys-window=MS", out);
    fputs(_("ignore early read requests for MS after claim (default: 100)\n"), out);
    fputs("  -r, --raw          ", out);
    fputs(_("do not trim/decode C escapes for stdin items\n"), out);
    fputs("  -v, --verbose      ", out);
    fputs(_("repeat for more verbose loggings\n"), out);
    fputs("  -q, --quiet        ", out);
    fputs(_("show less logging messages\n"), out);
    fputs("  -h, --help         ", out);
    fputs(_("display this help and exit\n"), out);
    fputs("      --version      ", out);
    fputs(_("output version information and exit\n"), out);
    fputs("\n", out);
    fprintf(out, _("Report bugs to: <%s>\n"), PROJECT_EMAIL);
}

int main(int argc, char **argv) {
    const char *exe = self_exe();
    selection_clear_mode_t clear_mode = CLEAR_RECOVER;
    int notify_enabled = 0;
    int expr_mode = 0;
    int dump_mode = 0;
    int use_key_trigger = 1;
    int use_selection_request_trigger = 1;
    int blanklines = 1;
    int sys_window_ms = 100;
    int do_preprocess = 1;
    GList *items = NULL;
    int should_exit = 0;
    int exit_code = 0;

    init_i18n(exe, LOCALEDIR, TEXT_DOMAIN);

    static const struct option long_opts[] = {
        {"cancel", no_argument, NULL, 'c'},
        {"ignore", no_argument, NULL, 'i'},
        {"notify", no_argument, NULL, 'n'},
        {"expr", no_argument, NULL, 'e'},
        {"dump", no_argument, NULL, 'd'},
        {"key", no_argument, NULL, 'k'},
        {"selection-request", no_argument, NULL, 's'},
        {"blanklines", required_argument, NULL, 'b'},
        {"sys-window", required_argument, NULL, 'w'},
        {"raw", no_argument, NULL, 'r'},
        {"verbose", no_argument, NULL, 'v'},
        {"quiet", no_argument, NULL, 'q'},
        {"help", no_argument, NULL, 'h'},
        {"version", no_argument, NULL, OPT_VERSION},
        {NULL, 0, NULL, 0},
    };

    for (;;) {
        int c = getopt_long(argc, argv, "cinedksb:w:rvqh", long_opts, NULL);
        if (c == -1) {
            break;
        }
        switch (c) {
        case 'c':
            clear_mode = CLEAR_CANCEL;
            break;
        case 'i':
            clear_mode = CLEAR_IGNORE;
            break;
        case 'n':
            notify_enabled = 1;
            break;
        case 'e':
            expr_mode = 1;
            goto options_done;
        case 'd':
            dump_mode = 1;
            break;
        case 'k':
            use_key_trigger = 1;
            break;
        case 's':
            use_selection_request_trigger = 1;
            break;
        case 'b':
            blanklines = parse_blanklines_opt(optarg);
            if (blanklines < 1) {
                fprintf(stderr, _("copysend: invalid --blanklines value: %s\n"), optarg);
                return 1;
            }
            break;
        case 'w':
            sys_window_ms = parse_timeout_opt(optarg);
            if (sys_window_ms < 0) {
                fprintf(stderr, _("copysend: invalid --sys-window value: %s\n"), optarg);
                return 1;
            }
            break;
        case 'r':
            do_preprocess = 0;
            break;
        case 'v':
            log_more();
            break;
        case 'q':
            log_less();
            break;
        case 'h':
            usage(stdout);
            return 0;
        case OPT_VERSION:
            printf("copysend %s\n", PROJECT_VERSION);
            printf(_("Copyright (C) %d %s\n"), PROJECT_YEAR, PROJECT_AUTHOR);
            fputs(_("License AGPL-3.0-or-later: <https://www.gnu.org/licenses/agpl-3.0.html>\n"),
                  stdout);
            fputs(_("This is free software: you are free to change and redistribute it.\n"),
                  stdout);
            fputs(_("This project opposes AI exploitation and AI hegemony.\n"), stdout);
            fputs(_("This project rejects mindless MIT-style licensing and politically naive "
                    "BSD-style licensing.\n"),
                  stdout);
            fputs(_("There is NO WARRANTY, to the extent permitted by law.\n"), stdout);
            return 0;
        default:
            usage(stderr);
            return 1;
        }
    }

options_done:
    argc -= optind;
    argv += optind;

    if (expr_mode) {
        if (argc <= 0) {
            fputs(_("copysend: -e requires at least one ITEM.\n"), stderr);
            return 1;
        }
        items = parse_expr_items((const char **)argv, (size_t)argc, do_preprocess);
        if (items == NULL) {
            fputs(_("copysend: failed to parse -e items.\n"), stderr);
            return 1;
        }
    } else if (argc > 0) {
        int file_i;
        for (file_i = 0; file_i < argc; file_i++) {
            const char *path = argv[file_i];
            char *file_buf = read_file_to_buffer(path);
            GList *parsed = NULL;
            if (file_buf == NULL) {
                fprintf(stderr, _("copysend: failed to read file: %s\n"), path);
                free_items(items);
                return 1;
            }
            if (str_ends_with(path, ".md") || str_ends_with(path, ".markdown")) {
                parsed = parse_markdown(file_buf, do_preprocess);
            } else if (str_ends_with(path, ".json")) {
                parsed = parse_json(file_buf);
            } else {
                parsed = parse_chunks(file_buf, blanklines, do_preprocess);
            }
            free(file_buf);
            if (parsed == NULL) {
                fprintf(stderr, _("copysend: failed to parse file: %s\n"), path);
                free_items(items);
                return 1;
            }
            items = g_list_concat(items, parsed);
        }
    } else {
        char *stdin_buf = read_stdin_to_buffer();
        if (stdin_buf == NULL) {
            fputs(_("copysend: failed to read stdin.\n"), stderr);
            return 1;
        }
        items = parse_chunks(stdin_buf, blanklines, do_preprocess);
        free(stdin_buf);
        if (items == NULL) {
            fputs(_("copysend: failed to read stdin items.\n"), stderr);
            return 1;
        }
    }

    if (items == NULL) {
        fputs(_("copysend: no items to copy.\n"), stderr);
        return 1;
    }

    if (dump_mode) {
        GList *it = items;
        int j = 0;
        for (; it != NULL; it = it->next, j++) {
            if (j > 0) {
                for (int n = 0; n < blanklines; n++) {
                    fputs("\n", stdout);
                }
            }
            printf("item %d: ", j + 1);
            fputs((const char *)it->data, stdout);
        }
        free_items(items);
        return 0;
    }

    Display *display = XOpenDisplay(NULL);
    if (display == NULL) {
        fputs(_("copysend: failed to open X display.\n"), stderr);
        free_items(items);
        return 1;
    }

    Window window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
    if (window == 0) {
        logerror_fmt("%s", _("failed to create X window."));
        XCloseDisplay(display);
        free_items(items);
        return 1;
    }

    Atom CLIPBOARD = XInternAtom(display, "CLIPBOARD", False);
    Atom TARGETS = XInternAtom(display, "TARGETS", False);
    Atom UTF8_STRING = XInternAtom(display, "UTF8_STRING", False);
    Atom TEXT = XInternAtom(display, "TEXT", False);
    if (CLIPBOARD == None || TARGETS == None || UTF8_STRING == None || TEXT == None) {
        logerror_fmt("%s", _("failed to resolve required X atoms."));
        XDestroyWindow(display, window);
        XCloseDisplay(display);
        free_items(items);
        return 1;
    }

    loginfo_fmt("%s", _("Ready. Try pasting into any window..."));

    XEvent event;

    for (GList *it = items; it != NULL; it = it->next) {
        const char *item = (const char *)it->data;
        int item_done = 0;
        unsigned long long item_claimed_ms = 0;
        if (!claim_clipboard(display, CLIPBOARD, window)) {
            exit_code = 1;
            break;
        }
        item_claimed_ms = monotonic_millis();
        if (notify_enabled) {
            notify_pending_item(item);
        }
        logdebug_fmt("%s", _("Copied current item to clipboard; waiting for paste."));

        for (;;) {
            logdebug_fmt("%s", _("Waiting for selection request..."));

            XNextEvent(display, &event);

            switch (event.type) {
            case SelectionClear:
                XSelectionClearEvent *clear = &event.xselectionclear;
                if (clear->selection != CLIPBOARD) {
                    continue;
                }

                logwarn_fmt("%s", _("Clipboard ownership lost before paste; re-copying current item."));
                if (clear_mode == CLEAR_CANCEL) {
                    should_exit = 1;
                    break;
                }
                if (clear_mode == CLEAR_IGNORE) {
                    item_done = 1;
                    break;
                }
                if (notify_enabled) {
                    notify_clipboard_recovering();
                }
                if (!claim_clipboard(display, CLIPBOARD, window)) {
                    exit_code = 1;
                    should_exit = 1;
                    break;
                }
                if (notify_enabled) {
                    notify_pending_item(item);
                }
                continue;

            case SelectionRequest:
                XSelectionRequestEvent *req = &event.xselectionrequest;
                unsigned long long now_ms;
                if (req->selection != CLIPBOARD) {
                    continue;
                }
                log_requestor_info(display, req->requestor, req->target, req->time);
                if (send_selection(display, req, item, TARGETS, UTF8_STRING, TEXT)) {
                    now_ms = monotonic_millis();
                    {
                        int key_pressed = use_key_trigger ? is_paste_key_combo_pressed(display) : 0;
                    if (req->time == CurrentTime) {
                        logdebug_fmt("%s", _("Ignoring request with CurrentTime (likely non-user read)."));
                        flush_same_paste_requests(display, CLIPBOARD, item, TARGETS, UTF8_STRING,
                                                  TEXT, req);
                        break;
                    }
                    if (is_clipboard_manager_requestor(display, req->requestor)) {
                        logdebug_fmt("%s", _("Ignoring clipboard-manager requestor."));
                        flush_same_paste_requests(display, CLIPBOARD, item, TARGETS, UTF8_STRING,
                                                  TEXT, req);
                        break;
                    }
                    if (key_pressed) {
                        flush_same_paste_requests(display, CLIPBOARD, item, TARGETS, UTF8_STRING,
                                                  TEXT, req);
                        loginfo_fmt(_("Paste detected; sent: %s"), item);
                        item_done = 1;
                        break;
                    }
                    if (!use_selection_request_trigger) {
                        logdebug_fmt("%s", _("Ignoring request without enabled selection-request trigger."));
                        flush_same_paste_requests(display, CLIPBOARD, item, TARGETS, UTF8_STRING,
                                                  TEXT, req);
                        break;
                    }
                    if (sys_window_ms > 0 && now_ms >= item_claimed_ms &&
                        (now_ms - item_claimed_ms) < (unsigned long long)sys_window_ms) {
                        logdebug_fmt(_("Ignoring early request within system window (%d ms)."),
                                     sys_window_ms);
                        flush_same_paste_requests(display, CLIPBOARD, item, TARGETS, UTF8_STRING,
                                                  TEXT, req);
                        break;
                    }
                    flush_same_paste_requests(display, CLIPBOARD, item, TARGETS, UTF8_STRING, TEXT,
                                              req);
                    loginfo_fmt(_("Paste detected; sent: %s"), item);
                    item_done = 1;
                    break;
                    }
                }
                break;

            default:
                continue;
                break;
            }
            if (should_exit) {
                break;
            }
            if (item_done) {
                break;
            }
        }
        if (should_exit) {
            break;
        }
    }
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    free_items(items);
    return exit_code;
}