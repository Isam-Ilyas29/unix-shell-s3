/*
Host side of the multiplayer shell (@host): accepts players, runs their commands and votes, shares the output
*/

#ifndef _HOST_H_
#define _HOST_H_

#include "tokeniser.h"


bool is_host(Token* tokens, int length);
void run_host(Token* tokens, int length, char lwd[]);

#endif
