#include "s3.h"


int main(int argc, char *argv[])
{
    ///Stores the command line input
    char line[MAX_LINE];

    ///The last (previous) working directory
    char lwd[MAX_PROMPT_LEN-6];

    init_lwd(lwd);

    ///Stores pointers to command arguments.
    ///The first element of the array is the command name.
    char *args[MAX_ARGS];

    ///Argument count
    int argsc;

    while (1)
    {
        read_command_line(line, lwd);

        int length = strlen(line);
        if (length == 0) continue; ///No need to waste computation tokenising
        Token tokens[length];
        int token_count = tokenise(tokens, line, length);

        
        if (token_count == 0) ///Spaces/comment
        {
            continue;
        }
        else if (token_count < 0) ///Exhuastive check
        {
            fprintf(stderr, "tokenise");
            continue;
        }

        ///basic, cd, redirected, piped, batched
        launch_batch(tokens, token_count, lwd);
    }

    return 0;
    
}
