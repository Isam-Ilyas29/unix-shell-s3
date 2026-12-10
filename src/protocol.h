/*
_
*/

#ifndef _PROTOCOL_H_
#define _PROTOCOL_H_

#define MAX_LINE 1024
#define MAX_PARAMETERS 6 // Will never need more than 6 under the current protocol

typedef struct
{
    char raw[MAX_LINE]; // Single line filtered from continous stream
    char* sender; // NULL if no :[sender]
    char* command;
    char* parameters[MAX_PARAMETERS];
    int parameter_count;
} Message;


int parse_message(const char* line, Message* msg);

#endif
