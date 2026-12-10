#include "vote.h"
#include "session.h"

#include <string.h>
#include <time.h>
#include <errno.h>


// Voting
// Executor waits on voters
static bool vote_is_open = false;
static int vote_ID;
static char vote_cmd[MAX_LINE];
static int vote_yes;
static int vote_no;
static int vote_need; // Unanimous
static time_t vote_deadline;
static char voters[MAX_USERS][16]; // Who has voted (one vote each)
static int voter_count;

static pthread_mutex_t vote_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t vote_cond = PTHREAD_COND_INITIALIZER;

// Proposer intuitively counts as yes
void vote_open(int ID, const char* cmd, const char* proposer, int need)
{
    pthread_mutex_lock(&vote_lock);

    // Initi
    vote_is_open = true;
    vote_ID = ID;
    snprintf(vote_cmd, sizeof(vote_cmd), "%s", cmd);
    vote_yes = 1;
    vote_no = 0;
    vote_need = need;
    vote_deadline = time(NULL) + VOTE_TIME;
    strcpy(voters[0], proposer);
    voter_count = 1;

    pthread_mutex_unlock(&vote_lock);
}

// Count a single valid note
int vote_cast(const char* nick, bool yes)
{
    int res = 0;
    pthread_mutex_lock(&vote_lock);

    if (!vote_is_open)
    {
        res = -1;
    }
    for (int i = 0; i < voter_count && res == 0; ++i)
    {
        // Check Already voted
        if (strcmp(voters[i], nick) == 0)
        {
            res = -1;
        }
    }

    if (res == 0 && voter_count < MAX_USERS)
    {
        strcpy(voters[voter_count++], nick);
        
        if (yes) vote_yes++;
        else vote_no++;
        
        pthread_cond_signal(&vote_cond); // Wake executor
    }

    pthread_mutex_unlock(&vote_lock);
    return res;
}

// Return curent vote information
bool vote_status(int* id, int* yes, int* no, int* need, int* secs, char* cmd)
{
    pthread_mutex_lock(&vote_lock);

    bool open = vote_is_open;
    *id = vote_ID;
    *yes = vote_yes;
    *no = vote_no;
    *need = vote_need;
    *secs = (int)(vote_deadline - time(NULL));
    strcpy(cmd, vote_cmd);

    pthread_mutex_unlock(&vote_lock);
    return open;
}

// Finalise/End vote
bool vote_wait(void)
{
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += VOTE_TIME;

    pthread_mutex_lock(&vote_lock);

    // timedwait returns ETIMEDOUT once the deadline passes
    // Has everyone voted, are there enough yes votes, has time ran out?
    bool timed_out = false;
    while (vote_yes < vote_need && vote_no == 0 && !timed_out)
    {
        timed_out = pthread_cond_timedwait(&vote_cond, &vote_lock, &deadline) == ETIMEDOUT;
    }

    bool passed = vote_yes >= vote_need && vote_no == 0; // Use vote_need so can flexibly change away from unananimous votes in the future
    vote_is_open = false;

    pthread_mutex_unlock(&vote_lock);
    return passed;
}


// Draws a vote box
// +------------------------------+
// | Run rm -rf src?              |
// | [=======|=======|-------]    |
// | yes 1   no 1   needs 3   8s  |
// +------------------------------+
void print_poll(FILE* out, int yes, int no, int need, int secs, const char* cmd)
{
    char text[64];
    int segment = (BOX_WIDTH - 2 - (need - 1)) / need; // Each voter gets an equal share of the bar
    int bar_width = 2 + need * segment + (need - 1); // Brackets + segments + | between them

    fprintf(out, "+------------------------------+\n");

    snprintf(text, sizeof(text), "Run %s?", cmd);
    fprintf(out, "| %-28.28s |\n", text);

    // Bar: green = yes, red = no, dim = not voted yet
    fprintf(out, "| [");
    for (int i = 0; i < need; ++i)
    {
        if (i < yes)
        {
            fprintf(out, "\033[32m");
        }
        else if (i < yes + no)
        {
            fprintf(out, "\033[31m");
        }
        else
        {
            fprintf(out, "\033[2m");
        }

        for (int j = 0; j < segment; ++j)
        {
            fputc(i < yes + no ? '=' : '-', out);
        }
        fprintf(out, "\033[0m");

        if (i < need - 1)
        {
            fputc('|', out);
        }
    }
    fprintf(out, "%-*s |\n", BOX_WIDTH - bar_width + 1, "]"); // Pad so the right edge lines up

    snprintf(text, sizeof(text), "yes %d   no %d   needs %d   %ds", yes, no, need, secs);
    fprintf(out, "| %-28.28s |\n", text);

    fprintf(out, "+------------------------------+\n");
    fflush(out);
}

// Final line of a vote
void print_vote_result(FILE* out, bool passed)
{
    if (passed)
    {
        fprintf(out, "\033[32mv passed - running\033[0m\n");
    }
    else
    {
        fprintf(out, "\033[31mx rejected - nothing ran\033[0m\n");
    }
    fflush(out);
}
