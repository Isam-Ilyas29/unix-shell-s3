#include "network.h"
#include "tcp_helpers.h"
#include "protocol.h"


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

    int fd;
    if ((fd = tcp_accept(listen_fd, NULL)) == -1)
    {
        close(listen_fd);
        return;
    }

    Buffer line = {0};
    char out[MAX_LINE]; // One complete line
    Message msg; // Parsed fields of completed line
    char reply[BUFFER_SIZE];
    size_t len;
    int status;

    while ((status = read_line(fd, &line, out, sizeof(out))) == 1)
    {
        // Invalid command
        if (parse_message(out, &msg) == -1)
        {
            len = snprintf(reply, sizeof(reply), "ERR_UNKNOWNCOMMAND :bad message\n");
        }
        else
        {
            print_msg(&msg);
            len = snprintf(reply, sizeof(reply), "NOTICE :got %s\n", msg.command);
        }

        // Write back
        if (tcp_write(fd, reply, &len) == -1)
        {
            break;
        }
    }

    // Report why loop ended
    if (status == 0)
    {
        printf("client left\n");
    }
    else if (status == -1)
    {
        printf("bad line or connection error\n");
    }

    close(fd);
    close(listen_fd);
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
