#ifndef _TOKENISER_H_
#define _TOKENISER_H_

#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>

#define MAX_LINE 1024
#define MAX_TOKEN_LEN MAX_LINE
#define MAX_ARGS 128
#define MAX_PROMPT_LEN 256


bool has_char(int val, char arr[], int length);

typedef enum
{
    START,
    WORD,
    COMMENT,
    GREATER_THAN,
    SINGLE_QUOTE,
    DOUBLE_QUOTE,
    BACKSLASH,
    DQ_BACKSLASH
} State;

typedef enum
{
    TOKEN_WORD,
    TOKEN_OP,
} TokenType;

typedef struct
{
    TokenType type;
    char token[MAX_TOKEN_LEN]; // TODO: Make this take less space
    unsigned int length;
} Token;

int tokenise(Token* tokens, char line[], int length);

#endif
