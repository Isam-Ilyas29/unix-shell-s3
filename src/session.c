#include "session.h"
#include "tcp_helpers.h"


// Shared by every reader thread (shared resource)
static User* users[MAX_USERS];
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
