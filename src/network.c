#include "network.h"
#include "tcp_helpers.h"
#include "protocol.h"
#include "session.h"

#include <pthread.h>
#include <ctype.h>


// Local helpers
static bool is_valid_nick(const char* nick)
{
    size_t n = strlen(nick);
    if (n == 0 || n > 15)
    {
        return false;
    }

    for (size_t i = 0; i < n; ++i)
    {
        if (!isalnum((unsigned char)nick[i]))
        {
            return false;
        }
    }
    return true;
}

// One per user (read -> action)
static void* reader_thread(void* arg)
{
    User* user = (User*)arg;
    char out[MAX_LINE]; // One complete line
    Message msg; // Parsed fields of completed line
    char reply[BUFFER_SIZE];

    while (read_line(user->fd, &user->line, out, sizeof(out)) == 1)
    {
        // Invalid
        if (parse_message(out, &msg) == -1)
        {
            send_msg(user->fd, "ERR_UNKNOWNCOMMAND\n");
        }
        // Join with nick
        else if (strcmp(msg.command, "NICK") == 0)
        {
            if (user->nick[0] != '\0')
            {
                send_msg(user->fd, "ERR_ALREADYREGISTERED\n"); // TODO: add this to application_protocol.png
            }
            else if (msg.parameter_count == 0)
            {
                send_msg(user->fd, "ERR_NONICKNAMEGIVEN\n");
            }
            else if (!is_valid_nick(msg.parameters[0]))
            {
                send_msg(user->fd, "ERR_ERRONEUSNICKNAME\n");
            }
            else if (session_claim_nick(user, msg.parameters[0]) == -1)
            {
                send_msg(user->fd, "ERR_NICKNAMEINUSE\n");
            }
            else // Valid
            {
                snprintf(reply, sizeof(reply), "RPL_WELCOME %s %d\n", user->nick, user->colour);
                send_msg(user->fd, reply);

                snprintf(reply, sizeof(reply), ":%s JOIN %d\n", user->nick, user->colour);
                session_broadcast(reply);
                printf("%s joined\n", user->nick);
            }
        }
        else if (user->nick[0] == '\0')
        {
            send_msg(user->fd, "ERR_NONICKNAMEGIVEN\n");
        }
        // List users
        else if (strcmp(msg.command, "USERS") == 0)
        {
            char list[MAX_USERS * 16];
            session_get_users(list);
            snprintf(reply, sizeof(reply), "RPL_NAMES :%s\n", list);
            send_msg(user->fd, reply);
        }
        // Leave
        else if (strcmp(msg.command, "QUIT") == 0)
        {
            break;
        }
        else
        {
            snprintf(reply, sizeof(reply), "ERR_UNKNOWNCOMMAND :%.64s\n", msg.command);
            send_msg(user->fd, reply);
        }
    }

    session_remove(user);

    // Broadcast user leaving
    if (user->nick[0] != '\0')
    {
        snprintf(reply, sizeof(reply), ":%s PART :left\n", user->nick);
        session_broadcast(reply);
        printf("%s left\n", user->nick);
    }

    close(user->fd);
    free(user);

    return NULL;
}

// Host functions
bool is_host(Token* tokens, int length)
{
    return length > 0 && tokens[0].type == TOKEN_WORD && strcmp(tokens[0].token, "@host") == 0;
}

void run_host(Token* tokens, int length, char lwd[])
{
    // Prevent unused compiler warnings
    (void)tokens;
    (void)length;
    (void)lwd;

    int listen_fd;
    if ((listen_fd = tcp_listen(ANY_ADDR, SERVER_PORT)) == -1)
    {
        return;
    }
    printf("hosting on port %d\n", SERVER_PORT); // QOL

    // Accept users until full
    while (true)
    {
        int fd;
        if ((fd = tcp_accept(listen_fd, NULL)) == -1)
        {
            continue;
        }
        
        // Have to dynamically allocate on heap so it can outlive loop
        User* user = calloc(1, sizeof(User));
        user->fd = fd;

        if (session_add(user) == -1)
        {
            send_msg(fd, "ERR_SESSIONFULL :session is full\n");
            close(fd);
            free(user);
            continue;
        }

        pthread_t tid;
        pthread_create(&tid, NULL, reader_thread, user);
        // Marks a thread so its resources are automatically released when it finishes
        pthread_detach(tid);
    }
}

// Join functions
bool is_join(Token* tokens, int length)
{
    return length > 0 && tokens[0].type == TOKEN_WORD && strcmp(tokens[0].token, "@join") == 0;
}

void run_join(Token* tokens, int length, char lwd[])
{
    // Prevent unused compiler warnings
    (void)lwd; 

    if (length != 3)
    {
        fprintf(stderr, "usage: @join [ip] [nick]\n");
        return;
    }

    char* ip = tokens[1].token;
    char* nick = tokens[2].token;

    // Connect to host
    int fd;
    if ((fd = tcp_connect(ip, SERVER_PORT)) == -1)
    {
        return; // tcp_connect already prints why
    }

    // Send join request and introduce the client
    char buffer[BUFFER_SIZE];
    size_t len = snprintf(buffer, sizeof(buffer), "NICK %s\n", nick);
    int numbytes;

    if (tcp_write(fd, buffer, &len) == -1)
    {
        close(fd);
        return;
    }

    // Conversation loop
    bool is_running = true;

    while (is_running)
    {
        printf("[%s]> ", nick);
        
        // Ctrl-d or exit breaks conversation loop
        if (fgets(buffer, sizeof(buffer), stdin) == NULL || strcmp(buffer, "exit\n") == 0)
        {
            if (feof(stdin))
            {
                printf("\n"); // Bring cursor down a line for Ctrl-d
                clearerr(stdin); // Clears EOF flag after Ctrl-d
            }

            len = snprintf(buffer, sizeof(buffer), "QUIT :exit\n");
            tcp_write(fd, buffer, &len);
            is_running = false; // Exit
            continue;
        }

        // Send
        len = strlen(buffer);
        if (tcp_write(fd, buffer, &len) == -1)
        {
            is_running = false; // Failed send
            continue;
        }

        // Recieve
        if ((numbytes = tcp_read(fd, buffer, sizeof(buffer))) <= 0)
        {
            if (numbytes == 0) // Host has closed the connection
            {
                printf("host has closed connection\n");
            }
            is_running = false; // Host is gone
            continue;
        }

        printf("%.*s", numbytes, buffer);
    }

    close(fd);
}
