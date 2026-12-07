#include "stack.h"


bool stack_is_empty(const Stack* s)
{
    return s->top == 0;
}

int stack_size(const Stack* s)
{
    return s->top;
}

bool stack_peek(const Stack* s, Token** t)
{
    if (stack_is_empty(s)) return false;
    *t = s->stack[s->top - 1];
    return true;
}

bool stack_pop(Stack* s, Token** t)
{
    if (stack_is_empty(s)) return false;
    *t = s->stack[--s->top];
    return true;
}

bool stack_push(Stack* s, Token* t)
{
    if (s->top == STACK_SIZE) return false;
    s->stack[s->top++] = t;
    return true;
}
