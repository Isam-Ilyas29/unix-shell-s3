#include "protocol.h"

#include <string.h>


// We store pointers for each useful piece of information for each command
// Replacing the spaces with null terminators so each field can be read simply
// strtok is not safe for multithreading since it stores intermediate variables globally and reuses them at each call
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
