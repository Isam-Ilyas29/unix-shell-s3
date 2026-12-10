/*
_
*/

#ifndef _SESSION_H_
#define _SESSION_H_

#include "protocol.h"

#include <pthread.h>
#include <stdbool.h>

#define MAX_USERS 4

typedef struct
{
    int fd;
    char nick[16];
    int colour; // Terminal uses ANSI code
    Buffer line; // User's personal read buffer
} User;


int session_add(User* u);
void session_remove(User* u);

int session_claim_nick(User* u, const char* nick);

int session_broadcast(char* msg);

void session_get_users(char* out);

#endif
