#include "network.h"
#include "tcp_helpers.h"


// Host functions
bool is_host(Token* tokens, int length)
{
    return length > 0 && tokens[0].type == TOKEN_WORD && strcmp(tokens[0].token, "host") == 0;
}

void run_host(Token* tokens, int length, char lwd[])
{
    // Prevent unused compiler warnings
    (void)tokens;
    (void)length;
    (void)lwd;

    //printf("host: todo\n");
    int listen_fd = tcp_listen(ANY_ADDR, SERVER_PORT);
    int fd = tcp_accept(listen_fd, NULL);
    char buf[BUFFER_SIZE];
    int n;
    while ((n = tcp_read(fd, buf, sizeof(buf))) > 0)
        printf("%.*s", n, buf);
    close(fd);
    close(listen_fd);
}

// Join functions
bool is_join(Token* tokens, int length)
{
    return length > 0 && tokens[0].type == TOKEN_WORD && strcmp(tokens[0].token, "join") == 0;
}

void run_join(Token* tokens, int length, char lwd[])
{
    // Prevent unused compiler warnings
    (void)tokens;
    (void)length;
    (void)lwd;

    printf("join: todo\n");
}
