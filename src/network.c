#include "network.h"
#include "tcp_helpers.h"
#include "protocol.h"
#include "session.h"
#include "s3.h"
#include "vote.h"
#include "dryrun.h"

#include <pthread.h>
#include <ctype.h>


// Host functions

// These will capture a commands output so we can send it to the clients (since we are now redirecting files)
static FILE* cmd_out;
static FILE* cmd_in;

static char host_nick[16];

// Local helpers
static void host_clear()
{
    fprintf(cmd_out, "\r\033[K");
}

static void host_prompt()
{
    char dir[MAX_LINE];
    getcwd(dir, sizeof(dir));

    host_clear();
    fprintf(cmd_out, "[\033[%dm%s\033[0m - %s]$ ", session_get_colour(host_nick), host_nick, dir);
    fflush(cmd_out);
}

// Errors
static void host_error(const char* word)
{
    fprintf(cmd_out, "\033[31m%s\033[0m\n", word);
}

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

// Handoff helper
static int handoff(const char* nick)
{
    if (session_transfer_op(nick) == -1)
    {
        return -1;
    }

    char msg[32];
    snprintf(msg, sizeof(msg), "OP %s\n", nick);
    session_broadcast(msg);
    host_clear();
    fprintf(cmd_out, "* \033[%dm%s\033[0m is now op\n", session_get_colour(nick), nick);
    host_prompt();

    return 0;
}

// Voting helpers
static void announce_vote()
{
    int id, yes, no, need, secs;
    char cmd[MAX_LINE];
    char msg[MAX_LINE + 64];

    if (vote_status(&id, &yes, &no, &need, &secs, cmd))
    {
        snprintf(msg, sizeof(msg), "POLL %d %d %d %d %d :%s\n", id, yes, no, need, secs, cmd);
        session_broadcast(msg);
        host_clear();
        print_poll(cmd_out, yes, no, need, secs, cmd);
        host_prompt();
    }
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
                backlog_send(user->fd); // Query for a backlog

                // Announcing the OP user
                char op[16];
                session_get_op(op);
                snprintf(reply, sizeof(reply), "OP %s\n", op);
                send_msg(user->fd, reply);

                snprintf(reply, sizeof(reply), ":%s JOIN %d\n", user->nick, user->colour);
                session_broadcast(reply);
                host_clear();
                fprintf(cmd_out, "* \033[%dm%s\033[0m joined\n", user->colour, user->nick);
                host_prompt();

                // Share shared directory for their prompt
                char dir[MAX_LINE];
                getcwd(dir, sizeof(dir));
                snprintf(reply, sizeof(reply), "DIR :%.1000s\n", dir);
                send_msg(user->fd, reply);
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
            else if ((id = circular_queue_push(user->nick, msg.parameters[0], false)) == -1)
            {
                send_msg(user->fd, "CMD_REJECTED 0\n");
            }
            else
            {
                snprintf(reply, sizeof(reply), "CMD_ACCEPTED %d\n", id);
                send_msg(user->fd, reply);
            }
        }
        // Transfer OP
        else if (strcmp(msg.command, "HANDOFF") == 0)
        {
            if (!session_is_op(user->nick))
            {
                send_msg(user->fd, "ERR_NOTOP\n");
            }
            else if (msg.parameter_count == 0 || handoff(msg.parameters[0]) == -1)
            {
                send_msg(user->fd, "ERR_NOSUCHNICK\n");
            }
        }
        // Takeback OP (only host)
        else if (strcmp(msg.command, "TAKEBACK") == 0)
        {
            send_msg(user->fd, "ERR_NOTOP\n");
        }
        // Propose vote
        else if (strcmp(msg.command, "POLL") == 0 && msg.parameter_count > 0)
        {
            int id;
            if ((id = circular_queue_push(user->nick, msg.parameters[0], true)) == -1)
            {
                send_msg(user->fd, "CMD_REJECTED 0\n");
            }
            else
            {
                snprintf(reply, sizeof(reply), "CMD_ACCEPTED %d\n", id);
                send_msg(user->fd, reply);
            }
        }
        // Cast vote
        else if (strcmp(msg.command, "VOTE") == 0 && msg.parameter_count > 0)
        {
            if (vote_cast(user->nick, msg.parameters[0][0] == 'y') == -1)
            {
                send_msg(user->fd, "ERR_NOSUCHPOLL\n");
            }
            else
            {
                announce_vote();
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
        host_clear();
        fprintf(cmd_out, "* \033[%dm%s\033[0m left\n", user->colour, user->nick);
        host_prompt();
    }

    // OP left so the seat goes back to the host
    if (user->nick[0] != '\0' && session_is_op(user->nick))
    {
        handoff(host_nick);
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

    // Note: we are printing to our command output file now (not stdout)
    host_prompt();

    while (fgets(line, sizeof(line), cmd_in) != NULL)
    {
        line[strcspn(line, "\n")] = '\0'; // Remove newline

        if (strcmp(line, "exit") == 0)
        {
            break;
        }
        // Host proposes a vote (doesn't need to be op)
        else if (strncmp(line, "@vote ", 6) == 0)
        {
            if (circular_queue_push(nick, line + 6, true) == -1)
            {
                host_error("CMD_REJECTED");
            }
        }
        // Host votes on the open vote
        else if (strcmp(line, "@yes") == 0 || strcmp(line, "@no") == 0)
        {
            if (vote_cast(nick, line[1] == 'y') == -1)
            {
                host_error("ERR_NOSUCHPOLL");
            }
            else
            {
                announce_vote();
            }
        }
        // List everyone in the session
        else if (strcmp(line, "@users") == 0)
        {
            char list[MAX_USERS * 17]; // nick (15) + space + '\0'
            session_get_users(list);
            fprintf(cmd_out, "* users: %s\n", list);
        }
        // Host takes the seat back at any time
        else if (strcmp(line, "@takeback") == 0)
        {
            handoff(nick);
        }
        // Host transfers the seat 
        else if (strncmp(line, "@handoff ", 9) == 0)
        {
            if (!session_is_op(nick))
            {
                host_error("ERR_NOTOP");
            }
            else if (handoff(line + 9) == -1)
            {
                host_error("ERR_NOSUCHNICK");
            }
        }
        else if (line[0] != '\0' && !session_is_op(nick))
        {
            host_error("ERR_NOTOP");
        }
        else if (line[0] != '\0' && circular_queue_push(nick, line, false) == -1)
        {
            host_error("CMD_REJECTED");
        }

        host_prompt();
    }

    // Ctrl-d
    if (feof(cmd_in))
    {
        fprintf(cmd_out, "\n");
        clearerr(cmd_in); // Clears EOF flag so s3's prompt still works
    }

    circular_queue_end(); // Wakes the executor so the session ends
    return NULL;
}

// Responsible for controlling polls
static bool run_vote(Command* cmd)
{
    char msg[MAX_LINE];

    vote_open(cmd->ID, cmd->data, cmd->nick, session_get_count());
    announce_vote();

    // Show dryrun impact for rm or mv (WIP)
    char impact[64];
    if (dryrun(cmd->data, impact))
    {
        snprintf(msg, sizeof(msg), "NOTICE :%s\n", impact);
        session_broadcast(msg);
        host_clear();
        fprintf(cmd_out, "\033[33m! %s\033[0m\n", impact);
        host_prompt();
    }

    bool passed = vote_wait();

    snprintf(msg, sizeof(msg), "NOTICE :vote %d %s\n", cmd->ID, passed ? "passed" : "rejected");
    session_broadcast(msg);
    host_clear();
    print_vote_result(cmd_out, passed);
    host_prompt();
    return passed;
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

    // Keep copies of the real terminal (made once, readers may still print after a session ends)
    if (cmd_out == NULL)
    {
        fflush(stdout); // Flush buffer
        cmd_out = fdopen(dup(1), "w");  // assign file to stdout pos
        cmd_in = fdopen(dup(0), "r"); // assign file to stdin pos
    }

    // Host takes a slot but has no socket
    User host = {0};
    host.fd = -1;
    session_add(&host);
    session_claim_nick(&host, tokens[1].token);
    session_make_op(host.nick); // Host starts as op
    strcpy(host_nick, host.nick);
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
        // Voting logic
        if (cmd.is_vote && !run_vote(&cmd))
        {
            continue; // Not enough votes
        }

        // Communicate commands
        int colour = session_get_colour(cmd.nick);
        snprintf(msg, sizeof(msg), ":%s CMD %d :%s\n", cmd.nick, colour, cmd.data);
        session_broadcast(msg);
        if (strcmp(cmd.nick, host_nick) != 0)
        {
            host_clear();
            fprintf(cmd_out, "\033[%dm%s\033[0m$ %s\n", colour, cmd.nick, cmd.data);
        }

        // Tokenise
        int cmd_length = strlen(cmd.data);
        Token cmd_tokens[cmd_length];
        int token_count = tokenise(cmd_tokens, cmd.data, cmd_length);

        if (token_count > 0)
        {
            // Capture stdout + stderr in a temp file, stdin is /dev/null so cat can't steal the keyboard
            FILE* output = tmpfile(); // Stores our output
            int null_fd = open("/dev/null", O_RDONLY); // Special empty file

            fflush(stdout);

            dup2(null_fd, 0);
            dup2(fileno(output), 1);
            dup2(fileno(output), 2);
            close(null_fd);

            launch_batch(cmd_tokens, token_count, lwd);

            // Restore the terminal and read files
            fflush(stdout);
            dup2(dup(0), 0);
            dup2(dup(1), 1); 
            dup2(dup(2), 2);
            close(dup(0));
            close(dup(1));
            close(dup(2));

            // Send each line of output to clients
            char line[MAX_LINE - 16]; // Leaves room for "OUTPUT :" + "\n"
            rewind(output);
            host_clear();

            while (fgets(line, sizeof(line), output) != NULL)
            {
                line[strcspn(line, "\n")] = '\0';
                snprintf(msg, sizeof(msg), "OUTPUT :%s\n", line);
                session_broadcast(msg);
                backlog_add(msg);
                fprintf(cmd_out, "%s\n", line);
            }

            fclose(output); // Temp file deletes itself

            char dir[MAX_LINE];
            getcwd(dir, sizeof(dir));
            snprintf(msg, sizeof(msg), "DIR :%.1000s\n", dir);
            session_broadcast(msg);
            host_prompt();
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

// Client prompt, name and colour from RPL_WELCOME, directory from DIR (reader writes and both threads read)
static char client_nick[16];
static int client_colour = 0;
static char client_dir[MAX_LINE] = "?";

// e.g [isam - /foo/bar]$
static void client_prompt()
{
    char dir[MAX_LINE];
    int colour;

    pthread_mutex_lock(&join_lock);
    strcpy(dir, client_dir);
    colour = client_colour;
    pthread_mutex_unlock(&join_lock);

    printf("\r\033[K[\033[%dm%s\033[0m - %s]$ ", colour, client_nick, dir);
    fflush(stdout);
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
    else if (strcmp(cmd, "POLL") == 0 && msg->parameter_count >= 6)
    {
        print_poll(stdout, atoi(p1), atoi(msg->parameters[2]), atoi(msg->parameters[3]), atoi(msg->parameters[4]), msg->parameters[5]);
    }
    else if (strcmp(cmd, "NOTICE") == 0 && strncmp(p0, "vote ", 5) == 0)
    {
        print_vote_result(stdout, strstr(p0, "passed") != NULL);
    }
    else if (strcmp(cmd, "NOTICE") == 0 && strncmp(p0, "this will ", 10) == 0)
    {
        printf("\033[33m! %s\033[0m\n", p0); // Amber warning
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
        printf("\033[%sm%s\033[0m$ %s\n", p0, msg->sender, p1); // Name in their colour
    }
    else if (strcmp(cmd, "DIR") == 0)
    {
        pthread_mutex_lock(&join_lock);
        snprintf(client_dir, sizeof(client_dir), "%s", p0); // Need to have dir to format input
        pthread_mutex_unlock(&join_lock);
    }
    else if (strcmp(cmd, "CMD_ACCEPTED") == 0)
    {
        // Pass
    }
    else if (strcmp(cmd, "CMD_REJECTED") == 0)
    {
        printf("\033[31mrejected: %s\033[0m\n", p1);
    }
    else if (strcmp(cmd, "OP") == 0)
    {
        printf("* %s is now op\n", p0);
    }
    else if (strcmp(cmd, "RPL_WELCOME") == 0)
    {
        pthread_mutex_lock(&join_lock);
        client_colour = atoi(p1);
        pthread_mutex_unlock(&join_lock);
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

        printf("\r\033[K"); // Fresh line
        format_output(&msg);
        client_prompt(); // Prompt again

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
        printf("\r\033[Kdisconnected\n");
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
    snprintf(client_nick, sizeof(client_nick), "%s", nick);
    client_colour = 0;
    strcpy(client_dir, "?");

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
        client_prompt();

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
        else if (strcmp(input, "@yes") == 0)
        {
            snprintf(msg, sizeof(msg), "VOTE y\n");
        }
        else if (strcmp(input, "@no") == 0)
        {
            snprintf(msg, sizeof(msg), "VOTE n\n");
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
