#define _POSIX_C_SOURCE 200809L

#include <check.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../src/notify.h"
#include "../src/text.h"

static int with_stdin_data(const char *input, int (*reader)(item_list_t *items, int arg1, int arg2),
                           item_list_t *items, int arg1, int arg2) {
    int saved_fd = -1;
    int pipefd[2] = {-1, -1};
    ssize_t written;
    int rc;

    if (pipe(pipefd) != 0) {
        return 0;
    }
    saved_fd = dup(STDIN_FILENO);
    if (saved_fd < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return 0;
    }

    written = write(pipefd[1], input, strlen(input));
    close(pipefd[1]);
    if (written < 0 || (size_t)written != strlen(input)) {
        close(pipefd[0]);
        close(saved_fd);
        return 0;
    }

    if (dup2(pipefd[0], STDIN_FILENO) < 0) {
        close(pipefd[0]);
        close(saved_fd);
        return 0;
    }
    close(pipefd[0]);

    rc = reader(items, arg1, arg2);

    (void)dup2(saved_fd, STDIN_FILENO);
    close(saved_fd);
    return rc;
}

static int read_plain_adapter(item_list_t *items, int blanklines, int do_preprocess) {
    return read_items_from_stdin(items, blanklines, do_preprocess);
}

static int read_md_adapter(item_list_t *items, int do_preprocess, int unused) {
    (void)unused;
    return read_items_from_stdin_markdown(items, do_preprocess);
}

START_TEST(test_parse_blanklines_opt_valid_invalid) {
    ck_assert_int_eq(parse_blanklines_opt("1"), 1);
    ck_assert_int_eq(parse_blanklines_opt("3"), 3);
    ck_assert_int_eq(parse_blanklines_opt("0"), -1);
    ck_assert_int_eq(parse_blanklines_opt("-1"), -1);
    ck_assert_int_eq(parse_blanklines_opt("abc"), -1);
}
END_TEST

START_TEST(test_read_items_from_stdin_with_preprocess) {
    item_list_t items = {0};
    const char *input = "  foo\\nbar  \n\n\tbaz\\tqux\t\n";

    ck_assert_int_eq(with_stdin_data(input, read_plain_adapter, &items, 1, 1), 1);
    ck_assert_uint_eq(items.len, 2);
    ck_assert_str_eq(items.items[0], "foo\nbar");
    ck_assert_str_eq(items.items[1], "baz\tqux");
    item_list_free(&items);
}
END_TEST

START_TEST(test_read_items_from_stdin_raw_mode) {
    item_list_t items = {0};
    const char *input = "  foo\\nbar  \n\nbaz\n";

    ck_assert_int_eq(with_stdin_data(input, read_plain_adapter, &items, 1, 0), 1);
    ck_assert_uint_eq(items.len, 2);
    ck_assert_str_eq(items.items[0], "  foo\\nbar  \n");
    ck_assert_str_eq(items.items[1], "baz\n");
    item_list_free(&items);
}
END_TEST

START_TEST(test_read_items_from_stdin_blanklines_separator) {
    item_list_t items = {0};
    const char *input = "a\n\nb\n\n\nc\n";

    ck_assert_int_eq(with_stdin_data(input, read_plain_adapter, &items, 2, 1), 1);
    ck_assert_uint_eq(items.len, 2);
    ck_assert_str_eq(items.items[0], "a\n\nb");
    ck_assert_str_eq(items.items[1], "c");
    item_list_free(&items);
}
END_TEST

START_TEST(test_read_items_from_stdin_markdown_extract) {
    item_list_t items = {0};
    const char *input = "- first\n"
                        "* [ ] second\\nline\n"
                        "1. [x] third\n"
                        "2. fourth\n"
                        "not a list line\n";

    ck_assert_int_eq(with_stdin_data(input, read_md_adapter, &items, 1, 0), 1);
    ck_assert_uint_eq(items.len, 4);
    ck_assert_str_eq(items.items[0], "first");
    ck_assert_str_eq(items.items[1], "second\nline");
    ck_assert_str_eq(items.items[2], "third");
    ck_assert_str_eq(items.items[3], "fourth");
    item_list_free(&items);
}
END_TEST

START_TEST(test_notify_pending_body_text_short) {
    char *s = notify_pending_body_text("hello");
    ck_assert_ptr_nonnull(s);
    ck_assert_str_eq(s, "Pending: hello");
    free(s);
}
END_TEST

START_TEST(test_notify_pending_body_text_long_truncated) {
    char input[140];
    char *s;
    memset(input, 'a', sizeof(input) - 1);
    input[sizeof(input) - 1] = '\0';

    s = notify_pending_body_text(input);
    ck_assert_ptr_nonnull(s);
    ck_assert_int_eq((int)strlen(s), (int)(strlen("Pending: ") + 100 + strlen(" ...(more)")));
    ck_assert_str_eq(s + strlen(s) - strlen(" ...(more)"), " ...(more)");
    free(s);
}
END_TEST

static Suite *copysend_suite(void) {
    Suite *s = suite_create("copysend");
    TCase *tc_core = tcase_create("core");

    tcase_add_test(tc_core, test_parse_blanklines_opt_valid_invalid);
    tcase_add_test(tc_core, test_read_items_from_stdin_with_preprocess);
    tcase_add_test(tc_core, test_read_items_from_stdin_raw_mode);
    tcase_add_test(tc_core, test_read_items_from_stdin_blanklines_separator);
    tcase_add_test(tc_core, test_read_items_from_stdin_markdown_extract);
    tcase_add_test(tc_core, test_notify_pending_body_text_short);
    tcase_add_test(tc_core, test_notify_pending_body_text_long_truncated);
    suite_add_tcase(s, tc_core);

    return s;
}

int main(void) {
    Suite *s = copysend_suite();
    SRunner *sr = srunner_create(s);
    int failed;

    srunner_run_all(sr, CK_NORMAL);
    failed = srunner_ntests_failed(sr);
    srunner_free(sr);
    return failed == 0 ? 0 : 1;
}
