/*
TCP helper functions to deal with sockets (followed Beej's Guide to Network Programming Using Internet Sockets)
*/

#ifndef _NETWORK_H_
#define _NETWORK_H_

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define BUFFER_SIZE 1024
#define SERVER_PORT 12000
#define BACKLOG 10
#define ANY_ADDR "0.0.0.0"


// Structs and data
// Fill in sockaddr_in with an IP address and a port
static int set_socket_addr(struct sockaddr_in* addr, const char* ip, int port);

// Open listening socket
int tcp_listen(const char* ip, int port);

// Return new socket ID for new connection
int tcp_accept(int sockfd, struct sockaddr_in* client_addr);

// Connect
int tcp_connect(const char* ip, int port);

// Returns number of bytes read into buffer
int tcp_read(int sockfd, char* buffer, size_t n);

// Returns number of bytes sent out
int tcp_write(int sockfd, char* buffer, size_t* len);

#endif
