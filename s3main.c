#include "s3.h"


int main(int argc, char *argv[]){
    ///Stores the command line input
    char line[MAX_LINE];

    ///The last (previous) working directory
    char lwd[MAX_PROMPT_LEN-6];

    init_lwd(lwd);

    ///Stores pointers to command arguments.
    ///The first element of the array is the command name.
    char *args[MAX_ARGS];

    ///Stores the number of arguments
    int argsc;

    while (1) {
        read_command_line(line, lwd); ///Notice the additional parameter (required for prompt construction)

        int length = strlen(line);
        if (length == 0) continue; ///No need to waste computation tokenising
        Token tokens[length];
        int token_count = tokenise(tokens, line, length);
        if (token_count <= 0)
        {
            fprintf(stderr, "tokenise");
            continue;
        }

        ///cd
        if (is_cd(tokens, token_count)) {
            run_cd(tokens, token_count, lwd);
        }
        ///Command with redirection
        else if (command_with_redirection(tokens, token_count)) {
            launch_program_with_redirection(tokens, token_count);
            reap();
        }
        ///Basic command
        else {
            launch_program(tokens, token_count);
            reap();
        }
    }

    return 0;
    
}
