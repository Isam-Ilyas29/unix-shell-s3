#include "protocol.h"
#include "tcp_helpers.h"

#include <string.h>
#include <stdio.h>


/*
Abstraction to read data from our network. Line buffer is the continuous byte stream
which data is pulled into. If we have filled all the data we have fetched we tcp_read
again to pull more data. This function extracts one fully complete line and handles the \n
or \r\n trails. Returns 1 (has a full line), 0 (closed), -1 (error)
*/
int read_line(int fd, Buffer* line, char* out, size_t len)
{
    size_t i = 0;
    char c = '\0';

    // Loop until end of line or when it is full
    while (c != '\n' && i < len - 1)
    {
        // Determine if we need to read more data
        if (line->pos == line->len)
        {
            int n;
            if ((n = tcp_read(fd, line->data, sizeof(line->data))) <= 0)
            {
                return n; // 0 (closed), -1 (error)
            }
            line->len = n;
            line->pos = 0;
        }

        c = line->data[line->pos++];
        if (c != '\n')
        {
            out[i++] = c; // Fill our complete line out
        }
    }

    /// Loop ended because out filled up, not because of '\n'
    if (c != '\n')
    {
        return -1; // Line is too long
    }

    // Handle case where we have a \r
    if (i > 0 && out[i - 1] == '\r')
    {
        i--;
    }

    out[i] = '\0';
    return 1;
}

/*
We store pointers for each useful piece of information for each command. Replacing the
spaces with null terminators so each field can be read simply. strtok is not safe for
multithreading since it stores intermediate variablesglobally and reuses them at each call
*/
int parse_message(const char* line, Message* msg)
{
    // Clear message before filling with information
    memset(msg, 0, sizeof(*msg));

    if (strlen(line) >= MAX_LINE) // >= because we need to account for \0
    {
        return -1;
    }

    strcpy(msg->raw, line);

    // Our pointer
    char* p = msg->raw;
    char* space; // We want to replace space with null terminator so each field can be "read"

    // Sender
    if (*p == ':')
    {
        msg->sender = p + 1;
        if ((space = strchr(p, ' ')) == NULL)
        {
            return -1; // Invalid: sender without a command
        }
        *space = '\0';
        p = space + 1; // Move our pointer to next field
    }

    // Command
    msg->command = p;
    if (*p == '\0' || *p == ' ')
    {
        return -1; // Inalid: no command
    }
    if ((space = strchr(p, ' ')) == NULL)
    {
        return 0; // Command with no parameters
    }
    *space = '\0';
    p = space + 1;

    // Protocol (looping since these can be up to MAX_PARAMETERS words long)
    while (*p != '\0' && msg->parameter_count < MAX_PARAMETERS)
    {
        // ':' means that the rest of the line is one single parameter
        if (*p == ':')
        {
            msg->parameters[msg->parameter_count++] = p + 1;
            break;
        }

        msg->parameters[msg->parameter_count++] = p;
        if ((space = strchr(p, ' ')) == NULL) // No more spaces means no more parameters
        {
            break;
        }
        *space = '\0';
        p = space + 1;
    }

    return 0;
}

// Helper
void send_msg(int fd, char* data)
{
    size_t len = strlen(data);
    tcp_write(fd, data, &len);
}

// Debug helper
void print_msg(const Message* msg)
{
    printf("Sender=%s Command=%s Parameters=%d", msg->sender ? msg->sender : "(N/A)", msg->command, msg->parameter_count);
    for (int i = 0; i < msg->parameter_count; ++i)
    {
        printf(" [%s]", msg->parameters[i]);
    }
    printf("\n");
}
