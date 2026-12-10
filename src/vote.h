/*
//
*/

#ifndef _VOTE_H_
#define _VOTE_H_

#include <stdio.h>
#include <stdbool.h>

#define BOX_WIDTH 28 // Characters inside a vote box


// Voting
void vote_open(int ID, const char* cmd, const char* proposer, int need);
int vote_cast(const char* nick, bool yes);
bool vote_status(int* ID, int* yes, int* no, int* need, int* secs, char* cmd);
bool vote_wait();

// Drawing
void print_poll(FILE* out, int yes, int no, int need, int secs, const char* cmd);
void print_vote_result(FILE* out, bool passed);

#endif
