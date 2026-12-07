#include <stdbool.h>

#define MAX_LINE 1024
#define STACK_SIZE (MAX_LINE / 2)

#define STACK_INIT {0}


typedef struct Stack {
    char stack[STACK_SIZE];
    int top; // Number of items (index of next free slot)
} Stack;


bool stack_is_empty(const Stack* s);
int stack_size(const Stack* s);

bool stack_peek(const Stack* s, char* c);
bool stack_pop(Stack* s, char* c);
bool stack_push(Stack* s, char c);
