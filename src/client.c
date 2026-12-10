#include "client.h"
#include "tcp_helpers.h"
#include "protocol.h"
#include "vote.h"

#include <pthread.h>
#include <stdlib.h>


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
