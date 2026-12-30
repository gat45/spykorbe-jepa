#pragma once
#include <stdbool.h>
bool muse_passkey_request(void);
bool muse_passkey_consume(void);
void muse_passkey_run(void) __attribute__((noreturn));

bool muse_passkey_resume_pending(void);
void muse_passkey_resume_clear(void);
