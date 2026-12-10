/*
Client side of the multiplayer shell (@join): sends what you type to the host and prints what the host sends back
*/

#ifndef _CLIENT_H_
#define _CLIENT_H_

#include "tokeniser.h"


bool is_join(Token* tokens, int length);
void run_join(Token* tokens, int length, char lwd[]);

#endif
