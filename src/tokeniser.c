#include "tokeniser.h"

#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>

#define MAX_LINE 1024
#define MAX_TOKEN_LEN MAX_LINE
#define MAX_ARGS 128
#define MAX_PROMPT_LEN 256


bool has_char(int val, char arr[], int length)
{
    for (size_t i = 0; i < length; ++i)
    {
        if (arr[i] == val) return true;
    }
    return false;
}

int tokenise(Token* tokens, char line[], int length)
{
    assert(length >= 0 && length < MAX_LINE);

    // Remove trailing \n
    if (length > 0 && line[length - 1] == '\n')
    {
        line[length - 1] = '\0';
        length--;
    }

    State current_state = START;

    char buffer[MAX_LINE];
    unsigned int buffer_count = 0;

    int token_count = 0;

    char op[] = {'|', ';', '(', ')', '<'};
    const int op_length = sizeof(op) / sizeof(char);

    // State transition
    for (size_t i = 0; i < length; ++i)
    {
        switch (current_state)
        {
            case START:
                // space / E
                if (line[i] == ' ' || line[i] == '\t' || line[i] == '\n') 
                {
                    ;
                }
                // op / op token
                else if (has_char(line[i], op, op_length)) 
                {
                    tokens[token_count].type = TOKEN_OP;
                    tokens[token_count].token[0] = line[i];
                    tokens[token_count].token[1] = '\0';
                    tokens[token_count].length = 1;
                    token_count++;
                }
                // ' / E   next_state = SINGLE_QUOTE
                else if (line[i] == '\'')
                {
                    current_state = SINGLE_QUOTE;
                }
                // # / E   next_state = COMMENT 
                else if (line[i] == '#')
                {
                    current_state = COMMENT;
                }
                // \ / E  next_state = BACKSLASH 
                else if (line[i] == '\\')
                {
                    current_state = BACKSLASH;
                }
                // " / E next_state = DOUBLE_QUOTE
                else if (line[i] == '\"')
                {
                    current_state = DOUBLE_QUOTE;
                }
                // > / E   next_state = GREATER_THAN 
                else if (line[i] == '>')
                {
                    current_state = GREATER_THAN;
                }
                // char / char     next_state = WORD
                else
                {
                    buffer[buffer_count] = line[i];
                    buffer_count++;

                    current_state = WORD;
                }
                break;
            case WORD:
                // # / #
                if (line[i] == '#')
                {
                    buffer[buffer_count] = '#';
                    buffer_count++;
                }
                // " / E    next_state = DOUBLE_QUOTE
                else if (line[i] == '\"')
                {
                    current_state = DOUBLE_QUOTE;
                }
                // \ / E    next_state = BACKSLASH
                else if (line[i] == '\\')
                {
                    current_state = BACKSLASH;
                }
                // > / end token    next_state = GREATER_THAN
                else if (line[i] == '>')
                {
                    tokens[token_count].type = TOKEN_WORD;
                    memcpy(tokens[token_count].token, buffer, buffer_count);
                    tokens[token_count].token[buffer_count] = '\0';
                    tokens[token_count].length = buffer_count;
                    token_count++;
                    buffer_count = 0;

                    current_state = GREATER_THAN;
                }
                // space / end token    next_state = START
                else if (line[i] == ' ' || line[i] == '\t' || line[i] == '\n')
                {
                    tokens[token_count].type = TOKEN_WORD;
                    memcpy(tokens[token_count].token, buffer, buffer_count);
                    tokens[token_count].token[buffer_count] = '\0';
                    tokens[token_count].length = buffer_count;
                    token_count++;
                    buffer_count = 0;

                    current_state = START;
                }
                // op / end token, op token     next_state = START
                else if (has_char(line[i], op, op_length))
                {
                    tokens[token_count].type = TOKEN_WORD;
                    memcpy(tokens[token_count].token, buffer, buffer_count);
                    tokens[token_count].token[buffer_count] = '\0';
                    tokens[token_count].length = buffer_count;
                    token_count++;
                    buffer_count = 0;

                    tokens[token_count].type = TOKEN_OP;
                    tokens[token_count].token[0] = line[i];
                    tokens[token_count].token[1] = '\0';
                    tokens[token_count].length = 1;
                    token_count++;

                    current_state = START;
                }
                // ' / E    next_state = SINGLE_QUOTE
                else if (line[i] == '\'')
                {
                    current_state = SINGLE_QUOTE;
                }
                // char / char
                else
                {
                    buffer[buffer_count] = line[i];
                    buffer_count++;
                }
                break;
            case COMMENT:
                // char / E
                // No need to store into buffer
                break;
            case GREATER_THAN:
                // > / >> token     next_state = START
                if (line[i] == '>')
                {
                    tokens[token_count].type = TOKEN_OP;
                    strcpy(tokens[token_count].token, ">>");
                    tokens[token_count].length = 2;
                    token_count++;

                    current_state = START;
                }
                // char / > token   next_state = START
                else
                {
                    tokens[token_count].type = TOKEN_OP;
                    strcpy(tokens[token_count].token, ">");
                    tokens[token_count].length = 1;
                    token_count++;

                    current_state = START;
                    i--;
                }
                break;
            case SINGLE_QUOTE:
                // ' / E    next_state = WORD
                if (line[i] == '\'')
                {
                    current_state = WORD;
                }
                // char / char
                else
                {
                    buffer[buffer_count] = line[i];
                    buffer_count++;
                }
                break;
            case DOUBLE_QUOTE:
                // " / E    next_state = WORD
                if (line[i] == '\"')
                {
                    current_state = WORD;
                }
                // \ / E    next_state = DQ_BACKSLASH
                else if (line[i] == '\\')
                {
                    current_state = DQ_BACKSLASH;
                }
                // char / char
                else
                {
                    buffer[buffer_count] = line[i];
                    buffer_count++;
                }
                break;
            case BACKSLASH:
                // char / char  next_state = WORD
                buffer[buffer_count] = line[i];
                buffer_count++;

                current_state = WORD;
                break;
            case DQ_BACKSLASH:
                // " / "    next_state = DOUBLE_QUOTE
                // \ / \    next_state = DOUBLE_QUOTE
                if (line[i] == '\"' || line[i] == '\\')
                {
                    buffer[buffer_count] = line[i];
                    buffer_count++;

                    current_state = DOUBLE_QUOTE;
                }
                // char / char  next_state = DOUBLE_QUOTE
                else
                {
                    buffer[buffer_count] = '\\';
                    buffer[++buffer_count] = line[i];
                    buffer_count++;

                    current_state = DOUBLE_QUOTE;
                }
                break;
        }
    }

    // Handle valid end states
    switch (current_state)
    {
        case START:
            break;
        case COMMENT:
            break;
        case WORD:
            tokens[token_count].type = TOKEN_WORD;
            memcpy(tokens[token_count].token, buffer, buffer_count);
            tokens[token_count].length = buffer_count;
            tokens[token_count].token[buffer_count] = '\0';
            token_count++;
            break;
        case GREATER_THAN:
            tokens[token_count].type = TOKEN_OP;
            strcpy(tokens[token_count].token, ">");
            tokens[token_count].length = 1;
            token_count++;
            break;
        default:
            return -1;
    }

    return token_count;
}

/*
TESTING
int main()
{
    char line[] = "echo foo \\| bar";
    unsigned int length = strlen(line);
    Token tokens[length];

    int token_count = tokenise(tokens, line, length);
    if (token_count< 0)
    {
        fprintf(stderr, "error\n");
    }

    for (int i = 0; i < token_count; ++i)
    {
        if (tokens[i].type == TOKEN_OP)
        {
            printf("OP  [");
        }
        else
        {
            printf("WORD [");
        }
        for (int j = 0; j < tokens[i].length; j++)
        {
            putchar(tokens[i].token[j]);
        }
        printf("]\n");
    }

    return 0;
}
*/
