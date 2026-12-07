#include "tcp_helpers.h"


// Structs and data
// Fill in sockaddr_in with an IP address and a port
static int set_socket_addr(struct sockaddr_in* addr, const char* ip, int port)
{
    addr->sin_family = AF_INET; // host byte order
    addr->sin_port = htons(port); // short, network order
    if (ip == NULL)
    {
        addr->sin_addr.s_addr = INADDR_ANY;
    }
    else
    {
        if (inet_pton(AF_INET, ip, &(addr->sin_addr)) <= 0)
        {
            return -1;
        }
    }
    memset(&(addr->sin_zero), 0, 8); // zero the padding
    
    return 0;
}

// Open listening socket
int tcp_listen(const char* ip, int port)
{
    // Get socket descriptor
    int sockfd;
    if ((sockfd = socket(AF_INET, SOCK_STREAM, 0)) == -1)
    {
        perror("socket");
        close(sockfd);
        return -1;
    }

    // Getting rid of the "Address already in use" error
    int yes = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int)) == -1)
    {
        perror("setsockopt");
        close(sockfd);
        return -1;
    }

    // Fill in with IP address and port
    struct sockaddr_in addr;
    if (set_socket_addr(&addr, ip, port) == -1)
    {
        fprintf(stderr, "tcp_listen: invalid IP address\n");
        close(sockfd);
        return -1;
    };

    // Bind IP address to socket
    if (bind(sockfd, (struct sockaddr*)&addr, sizeof(struct sockaddr)) == -1)
    {
        perror("bind");
        close(sockfd);
        return -1;
    }
    
    // Listen for connections on the socket
    if (listen(sockfd, BACKLOG) == -1)
    {
        perror("listen");
        close(sockfd);
        return -1;
    }

    return sockfd;
}

// Return new socket ID for new connection
int tcp_accept(int sockfd, struct sockaddr_in* client_addr)
{
    socklen_t sin_size = sizeof(struct sockaddr_in);
    int new_fd;
    if ((new_fd = accept(sockfd, (struct sockaddr*)client_addr, &sin_size)) == -1)
    {
        perror("accept");
        return -1;
    }
    return new_fd;
}

// Connect
int tcp_connect(const char* ip, int port)
{
    // Client must always have a host
    if (ip == NULL)
    {
        fprintf(stderr, "tcp_connect: no IP address is given\n");
        return -1;
    }

    // Get socket descriptor
    int sockfd;
    if ((sockfd = socket(AF_INET, SOCK_STREAM, 0)) == -1)
    {
        perror("socket");
        close(sockfd);
        return -1;
    }

    // Fill in with IP address and port
    struct sockaddr_in sockaddr;
    if (set_socket_addr(&sockaddr, ip, port) == -1)
    {
        fprintf(stderr, "tcp_connect: invalid IP address\n");
        close(sockfd);
        return -1;
    };

    // Connect to a host
    if (connect(sockfd, (struct sockaddr*)&sockaddr, sizeof(struct sockaddr)) == -1)
    {
        perror("connect");
        close(sockfd);
        return -1;
    }

    return sockfd;
}

// Returns number of bytes read into buffer
int tcp_read(int sockfd, char* buffer, size_t n)
{
    ssize_t numbytes;
    if ((numbytes = recv(sockfd, buffer, n, 0)) == -1)
    {
        perror("recv");
    }
    return numbytes;
}

// Returns number of bytes sent out
int tcp_write(int sockfd, char* buffer, size_t* len)
{
    ssize_t total = 0; // how many bytes we've sent
    ssize_t bytesleft = *len; // how many we have left to send 
    ssize_t n = 0;

    while (total < *len)
    {
        n = send(sockfd, buffer+total, bytesleft, MSG_NOSIGNAL); // MSG_NOSIGNAL prevents SIGPIPE error
        if (n == -1) break;
        total += n;
        bytesleft -= n;
    }

    *len = total; // return number actually sent here

    return n == -1 ? -1 : 0;
}
