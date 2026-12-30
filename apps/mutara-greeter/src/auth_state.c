#include "auth_state.h"

#include <stdio.h>
#include <string.h>

static void safe_copy(char *dst, size_t cap, const char *src) {
    if (cap == 0) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, cap, "%s", src);
}

static void wipe_secret(GreeterAuthModel *m) {
    volatile char *p = m->pending_secret;
    for (size_t i = 0; i < sizeof(m->pending_secret); ++i) {
        p[i] = '\0';
    }
}

void greeter_auth_init(GreeterAuthModel *m) {
    memset(m, 0, sizeof(*m));
    m->state = GREETER_STATE_IDLE;
}

GreeterAction greeter_auth_select_user(GreeterAuthModel *m, const char *username) {
    wipe_secret(m);
    m->has_error = false;
    m->error_message[0] = '\0';
    m->user_submitted = false;
    if (!username || username[0] == '\0') {
        m->selected_user[0] = '\0';
        m->state = GREETER_STATE_IDLE;
        return GREETER_ACTION_NONE;
    }
    safe_copy(m->selected_user, sizeof(m->selected_user), username);
    m->state = GREETER_STATE_AUTH_IN_FLIGHT;
    return GREETER_ACTION_START_AUTH;
}

void greeter_auth_on_prompt(GreeterAuthModel *m, bool is_secret) {
    (void)is_secret;
    m->state = GREETER_STATE_AWAITING_SECRET;
}

GreeterAction greeter_auth_submit(GreeterAuthModel *m, const char *password) {
    m->has_error = false;
    m->error_message[0] = '\0';
    m->user_submitted = true;

    if (m->state == GREETER_STATE_READY_NOPASSWD || m->state == GREETER_STATE_AUTHENTICATED) {
        m->state = GREETER_STATE_AUTHENTICATED;
        return GREETER_ACTION_START_SESSION;
    }

    safe_copy(m->pending_secret, sizeof(m->pending_secret), password ? password : "");
    if (m->state == GREETER_STATE_AWAITING_SECRET) {
        m->state = GREETER_STATE_AUTH_IN_FLIGHT;
        return GREETER_ACTION_RESPOND_SECRET;
    }

    if (m->selected_user[0] != '\0') {
        m->state = GREETER_STATE_AUTH_IN_FLIGHT;
        return GREETER_ACTION_START_AUTH;
    }
    return GREETER_ACTION_NONE;
}

GreeterAction greeter_auth_on_complete(GreeterAuthModel *m, bool is_authenticated) {
    wipe_secret(m);
    if (is_authenticated) {
        if (m->user_submitted) {
            m->state = GREETER_STATE_AUTHENTICATED;
            return GREETER_ACTION_START_SESSION;
        }
        /* Pre-authenticated via PAM nopasswdlogin: keep card visible until user presses Sign In */
        m->state = GREETER_STATE_READY_NOPASSWD;
        return GREETER_ACTION_NONE;
    }

    m->has_error = true;
    safe_copy(m->error_message, sizeof(m->error_message), "Invalid password. Please try again.");
    m->user_submitted = false;
    if (m->selected_user[0] != '\0') {
        m->state = GREETER_STATE_AUTH_IN_FLIGHT;
        return GREETER_ACTION_RESTART_AUTH;
    }
    m->state = GREETER_STATE_IDLE;
    return GREETER_ACTION_NONE;
}

const char *greeter_caps_lock_warning_text(bool caps_lock_on) {
    return caps_lock_on ? "Caps Lock is ON" : "";
}
