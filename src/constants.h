/*
Constants
*/

#ifndef _CONSTANTS_H_
#define _CONSTANTS_H_


// Shell
#define MAX_LINE 1024
#define MAX_TOKEN_LEN MAX_LINE
#define MAX_ARGS 128
#define MAX_PROMPT_LEN 256
#define STACK_SIZE (MAX_LINE / 2)

// Protocol
#define MAX_PARAMETERS 6 // Will never need more than 6 under the current protocol

// Session
#define MAX_USERS 4
#define VOTE_TIME 10 // Seconds
#define QUEUE_SIZE 8 // Seems reasonable
#define BACKLOG_LINES 10

// Voting
#define BOX_WIDTH 28 // Characters inside a vote box

// TCP
#define BUFFER_SIZE 1024
#define SERVER_PORT 12000
#define BACKLOG 10
#define ANY_ADDR "0.0.0.0"

#endif
