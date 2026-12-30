#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "../src/auth_state.h"

static void test_normal_password_login(void) {
    GreeterAuthModel m;
    greeter_auth_init(&m);

    assert(greeter_auth_select_user(&m, "mukti") == GREETER_ACTION_START_AUTH);
    assert(strcmp(m.selected_user, "mukti") == 0);
    assert(!m.has_error);

    greeter_auth_on_prompt(&m, true);
    assert(m.state == GREETER_STATE_AWAITING_SECRET);

    assert(greeter_auth_submit(&m, "hunter2") == GREETER_ACTION_RESPOND_SECRET);
    assert(strcmp(m.pending_secret, "hunter2") == 0);

    assert(greeter_auth_on_complete(&m, true) == GREETER_ACTION_START_SESSION);
    assert(m.state == GREETER_STATE_AUTHENTICATED);
}

static void test_failed_password_restarts_auth_without_deadlock(void) {
    GreeterAuthModel m;
    greeter_auth_init(&m);

    assert(greeter_auth_select_user(&m, "mukti") == GREETER_ACTION_START_AUTH);
    greeter_auth_on_prompt(&m, true);
    assert(greeter_auth_submit(&m, "wrongpw") == GREETER_ACTION_RESPOND_SECRET);

    GreeterAction act = greeter_auth_on_complete(&m, false);
    assert(act == GREETER_ACTION_RESTART_AUTH);
    assert(m.has_error);
    assert(strcmp(m.error_message, "Invalid password. Please try again.") == 0);
    assert(m.pending_secret[0] == '\0');
    assert(strcmp(m.selected_user, "mukti") == 0);

    /* Second attempt after LightDM re-prompts must succeed cleanly */
    greeter_auth_on_prompt(&m, true);
    assert(greeter_auth_submit(&m, "correctpw") == GREETER_ACTION_RESPOND_SECRET);
    assert(!m.has_error);
    assert(greeter_auth_on_complete(&m, true) == GREETER_ACTION_START_SESSION);
}

static void test_live_nopasswdlogin_waits_for_explicit_signin(void) {
    GreeterAuthModel m;
    greeter_auth_init(&m);

    assert(greeter_auth_select_user(&m, "mutara") == GREETER_ACTION_START_AUTH);
    /* PAM nopasswdlogin completes immediately without show-prompt */
    assert(greeter_auth_on_complete(&m, true) == GREETER_ACTION_NONE);
    assert(m.state == GREETER_STATE_READY_NOPASSWD);

    /* Single Enter / Sign In click launches XFCE session */
    assert(greeter_auth_submit(&m, "") == GREETER_ACTION_START_SESSION);
    assert(m.state == GREETER_STATE_AUTHENTICATED);

    /* OS-03: Caps Lock warning helper */
    assert(strcmp(greeter_caps_lock_warning_text(true), "Caps Lock is ON") == 0);
    assert(strcmp(greeter_caps_lock_warning_text(false), "") == 0);
}

int main(void) {
    test_normal_password_login();
    test_failed_password_restarts_auth_without_deadlock();
    test_live_nopasswdlogin_waits_for_explicit_signin();
    printf("PASS: test_auth_state (3/3 scenarios verified)\n");
    return 0;
}
