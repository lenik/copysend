#define _POSIX_C_SOURCE 200809L

#include <check.h>
#include <glib.h>

#include "../src/text.h"

START_TEST(test_parse_blanklines_opt_valid_invalid) {
    ck_assert_int_eq(parse_blanklines_opt("1"), 1);
    ck_assert_int_eq(parse_blanklines_opt("3"), 3);
    ck_assert_int_eq(parse_blanklines_opt("0"), -1);
    ck_assert_int_eq(parse_blanklines_opt("-1"), -1);
    ck_assert_int_eq(parse_blanklines_opt("abc"), -1);
}
END_TEST

START_TEST(test_read_items_from_stdin_with_preprocess) {
    GList *items = NULL;
    const char *input = "  foo\\nbar  \n\n\tbaz\\tqux\t\n";

    items = parse_chunks(input, 1, 1);
    ck_assert_ptr_nonnull(items);
    ck_assert_uint_eq(g_list_length(items), 2);
    ck_assert_str_eq((const char *)g_list_nth_data(items, 0), "foo\nbar");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 1), "baz\tqux");
    free_items(items);
}
END_TEST

START_TEST(test_read_items_from_stdin_raw_mode) {
    GList *items = NULL;
    const char *input = "  foo\\nbar  \n\nbaz\n";

    items = parse_chunks(input, 1, 0);
    ck_assert_ptr_nonnull(items);
    ck_assert_uint_eq(g_list_length(items), 2);
    ck_assert_str_eq((const char *)g_list_nth_data(items, 0), "  foo\\nbar  \n");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 1), "baz\n");
    free_items(items);
}
END_TEST

START_TEST(test_read_items_from_stdin_blanklines_separator) {
    GList *items = NULL;
    const char *input = "a\n\nb\n\n\nc\n";

    items = parse_chunks(input, 2, 1);
    ck_assert_ptr_nonnull(items);
    ck_assert_uint_eq(g_list_length(items), 2);
    ck_assert_str_eq((const char *)g_list_nth_data(items, 0), "a\n\nb");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 1), "c");
    free_items(items);
}
END_TEST

START_TEST(test_read_items_from_stdin_markdown_extract) {
    GList *items = NULL;
    const char *input = "- first\n"
                        "* [ ] second\\nline\n"
                        "1. [x] third\n"
                        "2. fourth\n"
                        "not a list line\n";

    items = parse_markdown(input, 1);
    ck_assert_ptr_nonnull(items);
    ck_assert_uint_eq(g_list_length(items), 4);
    ck_assert_str_eq((const char *)g_list_nth_data(items, 0), "first");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 1), "second\nline");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 2), "third");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 3), "fourth");
    free_items(items);
}
END_TEST

START_TEST(test_parse_json_array_values) {
    GList *items = NULL;
    const char *input = "[1, \"a\", true, {\"x\":2}]";

    items = parse_json(input);
    ck_assert_ptr_nonnull(items);
    ck_assert_uint_eq(g_list_length(items), 4);
    ck_assert_str_eq((const char *)g_list_nth_data(items, 0), "1");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 1), "\"a\"");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 2), "true");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 3), "{\"x\":2}");
    free_items(items);
}
END_TEST

START_TEST(test_parse_json_object_values) {
    GList *items = NULL;
    const char *input = "{\"k1\":1,\"k2\":\"v\",\"k3\":[1,2]}";

    items = parse_json(input);
    ck_assert_ptr_nonnull(items);
    ck_assert_uint_eq(g_list_length(items), 3);
    ck_assert_str_eq((const char *)g_list_nth_data(items, 0), "1");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 1), "\"v\"");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 2), "[1,2]");
    free_items(items);
}
END_TEST

START_TEST(test_parse_expr_items_preprocess) {
    const char *argv_items[] = {"1", "2", "foo\\nbar"};
    GList *items = parse_expr_items(argv_items, 3, 1);
    ck_assert_ptr_nonnull(items);
    ck_assert_uint_eq(g_list_length(items), 3);
    ck_assert_str_eq((const char *)g_list_nth_data(items, 0), "1");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 1), "2");
    ck_assert_str_eq((const char *)g_list_nth_data(items, 2), "foo\nbar");
    free_items(items);
}
END_TEST

static Suite *text_suite(void) {
    Suite *s = suite_create("text");
    TCase *tc_core = tcase_create("core");

    tcase_add_test(tc_core, test_parse_blanklines_opt_valid_invalid);
    tcase_add_test(tc_core, test_read_items_from_stdin_with_preprocess);
    tcase_add_test(tc_core, test_read_items_from_stdin_raw_mode);
    tcase_add_test(tc_core, test_read_items_from_stdin_blanklines_separator);
    tcase_add_test(tc_core, test_read_items_from_stdin_markdown_extract);
    tcase_add_test(tc_core, test_parse_json_array_values);
    tcase_add_test(tc_core, test_parse_json_object_values);
    tcase_add_test(tc_core, test_parse_expr_items_preprocess);
    suite_add_tcase(s, tc_core);

    return s;
}

int main(void) {
    Suite *s = text_suite();
    SRunner *sr = srunner_create(s);
    int failed;

    srunner_run_all(sr, CK_NORMAL);
    failed = srunner_ntests_failed(sr);
    srunner_free(sr);
    return failed == 0 ? 0 : 1;
}
