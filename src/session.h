/*
_
*/

#ifndef _SESSION_H_
#define _SESSION_H_

#include "protocol.h"

#include <pthread.h>
#include <stdbool.h>

#define MAX_USERS 4
#define VOTE_TIME 10 // Seconds
#define QUEUE_SIZE 8 // Seems reasonable
#define BACKLOG_LINES 10

typedef struct
{
    int fd;
    char nick[16];
    int colour; // Terminal uses ANSI code
    Buffer line; // User's personal read buffer
} User;


int session_add(User* u);
void session_remove(User* u);

int session_claim_nick(User* u, const char* nick);

void session_broadcast(char* msg);

void session_get_users(char* out);

void session_make_op(const char* nick);
bool session_is_op(const char* nick);
int session_transfer_op(const char* nick);
void session_get_op(char* out);

int session_get_count();

void session_end(void);


// Voting
void vote_open(int ID, const char* cmd, const char* proposer, int need);
int vote_cast(const char* nick, bool yes);
bool vote_status(int* ID, int* yes, int* no, int* need, int* secs, char* cmd);
bool vote_wait();


// Backlog/history
void backlog_add(const char* line);
void backlog_send(int fd);


// Tracks circular_queue of commands where readers + host can push, whilst executor pops
typedef struct
{
    int ID; // Command ID (see application protocol specification for this project, i.e CMD_ACCEPTED [id])
    char nick[16];
    char data[MAX_LINE];
    bool is_vote;
} Command;

void circular_queue_init();
int circular_queue_push(const char* nick, const char* data, bool is_vote);
int circular_queue_pop(Command* out);
void circular_queue_end();

#endif
