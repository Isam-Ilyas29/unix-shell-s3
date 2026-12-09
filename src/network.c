#include "network.h"
#include "tcp_helpers.h"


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

    int listen_fd = tcp_listen(ANY_ADDR, SERVER_PORT);
    int fd = tcp_accept(listen_fd, NULL);
    char buf[BUFFER_SIZE];
    int n;
    char reply[BUFFER_SIZE];
    while ((n = tcp_read(fd, buf, sizeof(buf))) > 0)
    {
        printf("%.*s", n, buf);

        // Write back
        size_t len = snprintf(reply, sizeof(reply), "NOTICE :got %d bytes\n", n);
        if (tcp_write(fd, reply, &len) == -1)
        {
            break;
        }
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
    size_t len = snprintf(buffer, sizeof(buffer), "NICK %s\n", nick);;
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
