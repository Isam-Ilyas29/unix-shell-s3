#ifndef _TCP_HELPERS_H_
#define _TCP_HELPERS_H_

#include "tokeniser.h"

#define SERVER_PORT 12000
#define MAX_PLAYERS 4
#define MAX_LINE 1024
#define HISTORY_LINES 10
#define VOTE_TIME 10
#define PING_TIME 10


bool is_host(Token* tokens, int length);
void run_host(Token* tokens, int length, char lwd[]);

bool is_join(Token* tokens, int length);
void run_join(Token* tokens, int length, char lwd[]);

#endif
