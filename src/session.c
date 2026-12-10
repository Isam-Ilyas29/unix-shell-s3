#include "session.h"
#include "tcp_helpers.h"

#include <time.h>
#include <errno.h>


// Shared by every reader thread (shared resource)
static User* users[MAX_USERS];
static char op[16];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// https://talyian.github.io/ansicolors/
static const int colours[MAX_USERS] = {36, 35, 33, 31};


// Add user 
int session_add(User* u)
{
    int res = -1;
    pthread_mutex_lock(&lock);
    
    for (int i = 0; i < MAX_USERS; ++i)
    {
        // Fill empty slot
        if (users[i] == NULL)
        {
            users[i] = u;
            u->colour = colours[i];
            res = 0;
            break;
        }
    }

    pthread_mutex_unlock(&lock);
    return res;
}
// Remove user
void session_remove(User* u)
{
    pthread_mutex_lock(&lock);

    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] == u)
        {
            users[i] = NULL;
        }
    }

    pthread_mutex_unlock(&lock);
}

//
int session_claim_nick(User* u, const char* nick)
{
    int res = 0;
    pthread_mutex_lock(&lock);

    // Check if nick is taken
    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] != NULL && strcmp(users[i]->nick, nick) == 0)
        {
            res = -1;
        }
    }
    if (res == 0)
    {
        strcpy(u->nick, nick);
    }

    pthread_mutex_unlock(&lock);
    return res;
}

// Send messages to every user that has a nick
void session_broadcast(char* msg)
{
    pthread_mutex_lock(&lock);

    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] != NULL && users[i]->nick[0] != '\0')
        {
            send_msg(users[i]->fd, msg);
        }
    }

    pthread_mutex_unlock(&lock);
}

void session_get_users(char* out)
{
    out[0] = '\0';
    pthread_mutex_lock(&lock);

    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] != NULL && users[i]->nick[0] != '\0')
        {
            strcat(out, users[i]->nick);
            strcat(out, " ");
        }
    }

    pthread_mutex_unlock(&lock);
}

void session_make_op(const char* nick)
{
    pthread_mutex_lock(&lock);

    strcpy(op, nick);

    pthread_mutex_unlock(&lock);
}

bool session_is_op(const char* nick)
{
    pthread_mutex_lock(&lock);

    bool res = strcmp(op, nick) == 0;

    pthread_mutex_unlock(&lock);
    return res;
}

int session_transfer_op(const char* nick)
{
    int res = -1;
    pthread_mutex_lock(&lock);

    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] != NULL && strcmp(users[i]->nick, nick) == 0)
        {
            res = 0;
        }
    }
    if (res == 0)
    {
        strcpy(op, nick);
    }

    pthread_mutex_unlock(&lock);
    return res;
}

void session_get_op(char* out)
{
    pthread_mutex_lock(&lock);

    strcpy(out, op);

    pthread_mutex_unlock(&lock);
}

int session_get_colour(const char* nick)
{
    int colour = 0;
    pthread_mutex_lock(&lock);

    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] != NULL && strcmp(users[i]->nick, nick) == 0)
        {
            colour = users[i]->colour;
        }
    }

    pthread_mutex_unlock(&lock);
    return colour;
}

int session_get_count()
{
    int n = 0;
    pthread_mutex_lock(&lock);

    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] != NULL && users[i]->nick[0] != '\0')
        {
            n++;
        }
    }

    pthread_mutex_unlock(&lock);
    return n;
}

// Wake every reader so it cleans up its user (host ending the session)
void session_end(void)
{
    pthread_mutex_lock(&lock);

    for (int i = 0; i < MAX_USERS; ++i)
    {
        if (users[i] != NULL && users[i]->fd != -1)
        {
            // Use shutdown instead of close so it can wakeup threads stuck in recv
            shutdown(users[i]->fd, SHUT_RDWR);
        }
    }

    pthread_mutex_unlock(&lock);
}

// Backlog/history (not "true" real-time, but close enough considering time constraint of this project)
static char backlog[BACKLOG_LINES][MAX_LINE];
static int backlog_next = 0;
static int backlog_count = 0;
static pthread_mutex_t backlog_lock = PTHREAD_MUTEX_INITIALIZER;

void backlog_add(const char* line)
{
    pthread_mutex_lock(&backlog_lock);

    snprintf(backlog[backlog_next], MAX_LINE, "%s", line);
    backlog_next = (backlog_next + 1) % BACKLOG_LINES; // Wrapping
    if (backlog_count < BACKLOG_LINES) // We want to replace LRU lines
    {
        backlog_count++;
    }

    pthread_mutex_unlock(&backlog_lock);
}

void backlog_send(int fd)
{
    pthread_mutex_lock(&backlog_lock);

    int start = (backlog_next - backlog_count + BACKLOG_LINES) % BACKLOG_LINES;
    for (int i = 0; i < backlog_count; ++i)
    {
        send_msg(fd, backlog[(start + i) % BACKLOG_LINES]);
    }

    pthread_mutex_unlock(&backlog_lock);
}

// Command queue (producer-consumer)
static Command circular_queue[QUEUE_SIZE]; // Circular buffer (prevents shifting)
static int head = 0; // Next command to pop
static int count = 0; // Commands waiting
static int next_ID = 1; // ID to assign next command
static bool stopping = false; // Set when the host ends the session

static pthread_mutex_t queue_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t queue_cond = PTHREAD_COND_INITIALIZER; // Not empty

// Begin session
void circular_queue_init()
{
    pthread_mutex_lock(&queue_lock);

    head = 0;
    count = 0;
    stopping = false;

    pthread_mutex_unlock(&queue_lock);
}

// Add command, returns ID or -1 (full) -> producer
int circular_queue_push(const char* nick, const char* data, bool is_vote)
{
    int ID = -1;
    pthread_mutex_lock(&queue_lock);

    if (count < QUEUE_SIZE)
    {
        Command* c = &circular_queue[(head + count) % QUEUE_SIZE]; // Next free slot
        c->ID = next_ID++;
        strcpy(c->nick, nick);
        snprintf(c->data, sizeof(c->data), "%s", data);
        c->is_vote = is_vote;
        count++;
        ID = c->ID;

        pthread_cond_signal(&queue_cond); // Wake the executor
    }

    pthread_mutex_unlock(&queue_lock);
    return ID;
}

// Wait for next command -> consumer
int circular_queue_pop(Command* out)
{
    int res = -1;
    pthread_mutex_lock(&queue_lock);

    // While loop to prevent sneaker consumer and the wrong wakeup
    while (count == 0 && !stopping)
    {
        pthread_cond_wait(&queue_cond, &queue_lock); // Wait for commands
    }

    if (!stopping)
    {
        *out = circular_queue[head];
        head = (head + 1) % QUEUE_SIZE; // Wrap around
        count--;
        res = 0;
    }

    pthread_mutex_unlock(&queue_lock);
    return res;
}

// End session so wake the executor from queue_pop
void circular_queue_end()
{
    pthread_mutex_lock(&queue_lock);

    stopping = true;

    pthread_cond_broadcast(&queue_cond);
    pthread_mutex_unlock(&queue_lock);
}
