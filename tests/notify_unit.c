#define _POSIX_C_SOURCE 200809L

#include <check.h>
#include <stdlib.h>
#include <string.h>

#include "../src/notify.h"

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

static Suite *notify_suite(void) {
    Suite *s = suite_create("notify");
    TCase *tc_core = tcase_create("core");

    tcase_add_test(tc_core, test_notify_pending_body_text_short);
    tcase_add_test(tc_core, test_notify_pending_body_text_long_truncated);
    suite_add_tcase(s, tc_core);

    return s;
}

int main(void) {
    Suite *s = notify_suite();
    SRunner *sr = srunner_create(s);
    int failed;

    srunner_run_all(sr, CK_NORMAL);
    failed = srunner_ntests_failed(sr);
    srunner_free(sr);
    return failed == 0 ? 0 : 1;
}
