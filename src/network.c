#include "network.h"
#include "tcp_helpers.h"
#include "protocol.h"
#include "session.h"
#include "s3.h"

#include <pthread.h>
#include <ctype.h>


// Host functions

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

// One per user connected to host (read -> action)
static void* host_reader_thread(void* arg)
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
        // Run command (only OP)
        else if (strcmp(msg.command, "CMD") == 0 && msg.parameter_count > 0)
        {
            int id;
            if (!session_is_op(user->nick))
            {
                send_msg(user->fd, "ERR_NOTOP\n");
            }
            else if (strcmp(msg.parameters[0], "exit") == 0)
            {
                send_msg(user->fd, "CMD_REJECTED 0\n");
            }
            else if ((id = circular_queue_push(user->nick, msg.parameters[0])) == -1)
            {
                send_msg(user->fd, "CMD_REJECTED 0\n");
            }
            else
            {
                snprintf(reply, sizeof(reply), "CMD_ACCEPTED %d\n", id);
                send_msg(user->fd, reply);
            }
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

bool is_host(Token* tokens, int length)
{
    return length > 0 && tokens[0].type == TOKEN_WORD && strcmp(tokens[0].token, "@host") == 0;
}

// Shared by run_host and the accept thread
static int listen_fd;

// Accepts users
static void* accept_thread(void* arg)
{
    // Prevent unused compiler warning
    (void)arg;

    int fd;
    while ((fd = tcp_accept(listen_fd, NULL)) != -1)
    {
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
        pthread_create(&tid, NULL, host_reader_thread, user);
        // Marks a thread so its resources are automatically released when it finishes
        pthread_detach(tid);
    }

    return NULL;
}

// Host must also be treated as a user
static void* host_input_thread(void* arg)
{
    char* nick = (char*)arg;
    char line[MAX_LINE];

    printf("[%s]> ", nick);
    fflush(stdout);

    while (fgets(line, sizeof(line), stdin) != NULL)
    {
        line[strcspn(line, "\n")] = '\0'; // Remove newline

        if (strcmp(line, "exit") == 0)
        {
            break;
        }
        else if (line[0] != '\0' && !session_is_op(nick))
        {
            printf("not op\n");
        }
        else if (line[0] != '\0' && circular_queue_push(nick, line) == -1)
        {
            printf("command queue full\n");
        }

        printf("[%s]> ", nick);
        fflush(stdout);
    }

    // Ctrl-d
    if (feof(stdin))
    {
        printf("\n");
        clearerr(stdin); // Clears EOF flag so s3's prompt still works
    }

    circular_queue_end(); // Wakes the executor so the session ends
    return NULL;
}

void run_host(Token* tokens, int length, char lwd[])
{
    if (length != 2 || !is_valid_nick(tokens[1].token))
    {
        fprintf(stderr, "usage: @host [nick]\n");
        return;
    }

    if ((listen_fd = tcp_listen(ANY_ADDR, SERVER_PORT)) == -1)
    {
        return;
    }
    printf("hosting on port %d\n", SERVER_PORT); // QOL

    // Host takes a slot but has no socket
    User host = {0};
    host.fd = -1;
    session_add(&host);
    session_claim_nick(&host, tokens[1].token);
    session_make_op(host.nick); // Host starts as op
    circular_queue_init();

    pthread_t acceptor;
    pthread_t input;
    pthread_create(&acceptor, NULL, accept_thread, NULL);
    pthread_create(&input, NULL, host_input_thread, host.nick); // Producer

    // Main thread is the executor
    Command cmd;
    char msg[MAX_LINE + 32];

    while (circular_queue_pop(&cmd) == 0)
    {
        // Communicate commands
        snprintf(msg, sizeof(msg), ":%s CMD :%s\n", cmd.nick, cmd.data);
        session_broadcast(msg);

        // Tokenise
        int cmd_length = strlen(cmd.data);
        Token cmd_tokens[cmd_length];
        int token_count = tokenise(cmd_tokens, cmd.data, cmd_length);

        if (token_count > 0)
        {
            launch_batch(cmd_tokens, token_count, lwd);
        }
    }

    // exit wakes every thread
    session_broadcast("ERROR :host ended the session\n");
    session_end(); 
    shutdown(listen_fd, SHUT_RDWR);

    pthread_join(acceptor, NULL);
    pthread_join(input, NULL);
    close(listen_fd);
    session_remove(&host);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Join functions (client)

// For the client we need these (shared resources)
// Main and reader thread can communicate status of host via predicate (exit or read_line returning 0)
static int join_fd; // Socket to the host
static bool session_over; // Is join done

static pthread_mutex_t join_lock = PTHREAD_MUTEX_INITIALIZER;

static void set_done()
{
    pthread_mutex_lock(&join_lock);
    
    session_over = true;
    
    pthread_mutex_unlock(&join_lock);
}
static bool is_done()
{
    pthread_mutex_lock(&join_lock);
    
    bool done = session_over;

    pthread_mutex_unlock(&join_lock);
    return done;
}

// Helper
static void format_output(const Message* msg) // TODO: clean this
{
    const char* cmd = msg->command;
    const char* p0 = msg->parameter_count > 0 ? msg->parameters[0] : "";
    const char* p1 = msg->parameter_count > 1 ? msg->parameters[1] : "";

    if (strcmp(cmd, "OUTPUT") == 0)
    {
        printf("%s\n", p0);
    }
    else if (strcmp(cmd, "NOTICE") == 0)
    {
        printf("\033[2m* %s\033[0m\n", p0);
    }
    else if (strcmp(cmd, "JOIN") == 0 && msg->sender != NULL)
    {
        printf("* \033[%sm%s\033[0m joined\n", p0, msg->sender);
    }
    else if (strcmp(cmd, "PART") == 0 && msg->sender != NULL)
    {
        printf("* %s left\n", msg->sender);
    }
    else if (strcmp(cmd, "CMD") == 0 && msg->sender != NULL)
    {
        printf("\033[2m%s$ %s\033[0m\n", msg->sender, p0);
    }
    else if (strcmp(cmd, "CMD_ACCEPTED") == 0)
    {
        // Pass
    }
    else if (strcmp(cmd, "CMD_REJECTED") == 0)
    {
        printf("\033[31mrejected: %s\033[0m\n", p1);
    }
    else if (strcmp(cmd, "RPL_WELCOME") == 0)
    {
        printf("* welcome, you are \033[%sm%s\033[0m\n", p1, p0);
    }
    else if (strcmp(cmd, "RPL_NAMES") == 0)
    {
        printf("* users: %s\n", p0);
    }
    else if (strncmp(cmd, "ERR", 3) == 0)
    {
        printf("\033[31m%s %s\033[0m\n", cmd, p0);
    }
    else
    {
        printf("%s %s %s\n", cmd, p0, p1); // Unknown for now, show it anyway
    }
}

// Each client has their own (socket -> print)
static void* client_reader_thread(void* arg)
{
    // Prevent unused compiler warning
    (void) arg;

    Buffer line = {0};
    char out[MAX_LINE];
    Message msg;
    bool welcomed = false; // Track whether we have been welcomed

    while (read_line(join_fd, &line, out, sizeof(out)) == 1)
    {
        if (parse_message(out, &msg) == -1)
        {
            continue;
        }

        format_output(&msg);

        // Handle reply to NICK
        if (strcmp(msg.command, "RPL_WELCOME") == 0)
        {
            welcomed = true;
        }
        else if (!welcomed && strncmp(msg.command, "ERR", 3) == 0)
        {
            break;
        }
    }

    // Host has disconnected
    if (!is_done())
    {
        printf("disconnected\n");
        set_done();
    }

    return NULL;
}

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
    if ((join_fd = tcp_connect(ip, SERVER_PORT)) == -1)
    {
        return; // tcp_connect already prints why
    }
    session_over = false;

    // Introduce yourself
    char msg[MAX_LINE];
    snprintf(msg, sizeof(msg), "NICK %s\n", nick);
    send_msg(join_fd, msg);

    // Creates client reader thread
    pthread_t receiver;
    pthread_create(&receiver, NULL, client_reader_thread, NULL);

    char input[MAX_LINE]; 

    while (!is_done())
    {
        printf("[%s]> ", nick);
        fflush(stdout);

        // Ctrl-d
        if (fgets(input, sizeof(input), stdin) == NULL)
        {
            printf("\n");
            clearerr(stdin); // Clears EOF flag so s3's prompt still works
            strcpy(input, "exit\n");
        }

        // Host left while we were typing
        if (is_done())
        {
            break;
        }

        input[strcspn(input, "\n")] = '\0'; // Remove newline

        if (strcmp(input, "exit") == 0)
        {
            send_msg(join_fd, "QUIT :bye\n");
            break;
        }
        else if (input[0] == '\0')
        {
            continue; // Empty line
        }
        else if (strcmp(input, "@users") == 0)
        {
            snprintf(msg, sizeof(msg), "USERS\n");
        }
        else if (strncmp(input, "@whois ", 7) == 0)
        {
            snprintf(msg, sizeof(msg), "WHOIS %s\n", input + 7);
        }
        else if (strncmp(input, "@handoff ", 9) == 0)
        {
            snprintf(msg, sizeof(msg), "HANDOFF %s\n", input + 9);
        }
        else if (strcmp(input, "@takeback") == 0)
        {
            snprintf(msg, sizeof(msg), "TAKEBACK\n");
        }
        else if (strncmp(input, "@vote ", 6) == 0)
        {
            snprintf(msg, sizeof(msg), "POLL :%s\n", input + 6);
        }
        else
        {
            snprintf(msg, sizeof(msg), "CMD :%s\n", input); // "Other" words are shell commands
        }

        send_msg(join_fd, msg);
    }

    set_done();
    pthread_join(receiver, NULL);
    close(join_fd);
}
