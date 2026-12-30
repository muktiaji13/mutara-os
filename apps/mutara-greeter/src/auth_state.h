#ifndef MUTARA_GREETER_AUTH_STATE_H
#define MUTARA_GREETER_AUTH_STATE_H

#include <stdbool.h>

typedef enum {
    GREETER_STATE_IDLE = 0,
    GREETER_STATE_AUTH_IN_FLIGHT,
    GREETER_STATE_AWAITING_SECRET,
    GREETER_STATE_READY_NOPASSWD,
    GREETER_STATE_AUTHENTICATED
} GreeterPhase;

typedef enum {
    GREETER_ACTION_NONE = 0,
    GREETER_ACTION_START_AUTH,
    GREETER_ACTION_RESPOND_SECRET,
    GREETER_ACTION_START_SESSION,
    GREETER_ACTION_RESTART_AUTH
} GreeterAction;

typedef struct {
    GreeterPhase state;
    char selected_user[128];
    char pending_secret[256];
    char error_message[160];
    bool has_error;
    bool user_submitted;
} GreeterAuthModel;

void greeter_auth_init(GreeterAuthModel *m);
GreeterAction greeter_auth_select_user(GreeterAuthModel *m, const char *username);
void greeter_auth_on_prompt(GreeterAuthModel *m, bool is_secret);
GreeterAction greeter_auth_submit(GreeterAuthModel *m, const char *password);
GreeterAction greeter_auth_on_complete(GreeterAuthModel *m, bool is_authenticated);
const char *greeter_caps_lock_warning_text(bool caps_lock_on);

#endif
