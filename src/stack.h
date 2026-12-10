#ifndef _STACK_H_
#define _STACK_H_

#include "tokeniser.h"

#include <stdbool.h>

#include "constants.h"

#define STACK_INIT {0}

typedef struct Stack {
    int top; // Number of items (index of next free slot)
    Token* stack[STACK_SIZE]; // Pointers into the caller's token array (a Token is ~1KB)
} Stack;

// Potentially change bool to int to match C-style system programming (not important currently)
bool stack_is_empty(const Stack* s);
int stack_size(const Stack* s);

bool stack_peek(const Stack* s, Token** t);
bool stack_pop(Stack* s, Token** t);
bool stack_push(Stack* s, Token* t);

#endif
