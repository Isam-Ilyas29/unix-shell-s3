#include "s3.h"

#include "stack.h"
#include "host.h"
#include "client.h"


/// Builds a NULL-terminated argv from a token object
void tokens_to_argv(Token* tokens, int length, char *argv[])
{
    int n = 0;
    while (n < length && n < MAX_ARGS - 1)
    {
        argv[n] = tokens[n].token;
        n++;
    }
    argv[n] = NULL;
}

/// Simple for now, but will be expanded in a following section
void construct_shell_prompt(char shell_prompt[])
{
    char cwd[MAX_PROMPT_LEN-7];
    getcwd(cwd, sizeof(cwd));
    snprintf(shell_prompt, MAX_PROMPT_LEN, "[%s s3]$ ", cwd);
}

/// Prints a shell prompt and reads input from the user
void read_command_line(char line[], char lwd[])
{
    char shell_prompt[MAX_PROMPT_LEN];
    construct_shell_prompt(shell_prompt);
    printf("%s", shell_prompt);
    fflush(stdout); /// Imediately write to terminal

    if (fgets(line, MAX_LINE, stdin) == NULL)
    {
        /// Escape on Ctrl-D
        if (feof(stdin))
        {
            exit(0);
        }
        perror("fgets failed");
        exit(1);
    }

    /// Remove newline (enter)
    size_t len = strlen(line);
    if (len > 0 && line[len - 1] == '\n') {
        line[len - 1] = '\0';
    } else {
        fprintf(stderr, "s3: line too long\n");

        /// Throw away "extra" characters
        int c;
        while ((c = getchar()) != '\n' && c != EOF);
        line[0] = '\0';
    }
}

void parse_command(char line[], char *args[], int *argsc)
{
    /// Implements simple tokenization (space delimited)
    /// Note: strtok puts '\0' (null) characters within the existing storage,
    /// to split it into logical cstrings.
    /// There is no dynamic allocation.

    /// See the man page of strtok(...)
    char *token = strtok(line, " ");
    *argsc = 0;
    while (token != NULL && *argsc < MAX_ARGS - 1)
    {
        args[(*argsc)++] = token;
        token = strtok(NULL, " ");
    }

    args[*argsc] = NULL; /// args must be null terminated
}

/// Launch related functions
void child(char* argv[])
{
    execvp(argv[0], argv);
    perror(argv[0]); // Unrecognised command
    _exit(1);
}

void child_with_input_redirect(char* argv[], char file[])
{
    int fd = open(file, O_RDONLY);

    if (fd == -1)
    {
        perror("open");
        _exit(1);
    }

    dup2(fd, STDIN_FILENO);
    close(fd);
    child(argv);
}

void child_with_output_redirect(char* argv[], char file[], bool append)
{   
    int fd;
    if (append)
    {
        fd = open(file, O_WRONLY | O_CREAT | O_APPEND, 0644); // chmod 0664
    }
    else
    {
        fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644); // chmod 0664
    }

    if (fd == -1)
    {
        perror("open");
        _exit(1);
    }

    dup2(fd, STDOUT_FILENO);
    close(fd);
    child(argv);
}

void run_segment(Token* tokens, int length, int in_fd, int out_fd)
{
    /// Set stdout/stdin pipes so processes can communicate instead of printing to terminal
    if (in_fd != -1)
    {
        dup2(in_fd, STDIN_FILENO);
        close(in_fd);
    }
    if (out_fd != -1)
    {
        dup2(out_fd, STDOUT_FILENO);
        close(out_fd);
    }

    char* argv[MAX_ARGS];
    for (int i = 0; i < length; ++i)
    {   
        if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, "<") == 0)
        {
            char* file = tokens[i + 1].token;
            tokens_to_argv(tokens, i, argv);
            child_with_input_redirect(argv, file);
        }
        else if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, ">") == 0)
        {   
            char* file = tokens[i + 1].token;
            tokens_to_argv(tokens, i, argv);
            child_with_output_redirect(argv, file, false);
        }
        else if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, ">>") == 0)
        {
            char* file = tokens[i + 1].token;
            tokens_to_argv(tokens, i, argv);
            child_with_output_redirect(argv, file, true);
        }
    }
    tokens_to_argv(tokens, length, argv);
    child(argv);
}

/// 
void launch_program(Token* tokens, int length)
{
    /// exit
    if (length > 0 && strcmp(tokens[0].token, "exit") == 0)
    {
        exit(0);
    }

    /// Ensure redirection and pipes are valid
    if (!valid_pipes(tokens, length))
    {
        fprintf(stderr, "s3: pipes syntax error\n");
        return;
    }
    if (!valid_redirects(tokens, length))
    {
        fprintf(stderr, "s3: redirection syntax error\n");
        return;
    }

    int start_token_index = 0; /// Index of first token of the segment
    int prev_read_fd = -1; /// Read end of the previous pipe (so we can establish inter-process communication), becomes the next segment's stdin
    int child_count = 0; /// Know how many children to reap

    for (int i = 0; i <= length; ++i)
    {
        /// Loop until end of line or '|' (this denotes a segment)
        if (!((i == length)) && !command_with_pipe(&tokens[i], 1))
        {
            continue;
        }
        
        /// We have now reached the end of a segment
        Token* segment = &tokens[start_token_index];
        int segment_length = i - start_token_index;

        /// Do not create new pipe for last command
        int pipe_fd[2];
        if (!(i == length))
        {
            if (pipe(pipe_fd) == -1)
            {
                perror("pipe");
                exit(1);
            }
        }

        int rc = fork();
        if (rc < 0)
        {
            fprintf(stderr, "fork failed\n");
            exit(1);
        }
        else if (rc == 0)
        {
            // Child
            if ((i == length))
            {
                /// Last segment keeps the shell's stdout
                run_segment(segment, segment_length, prev_read_fd, -1);
            }
            else
            {
                /// Every segment except the last writes into a new pipe
                close(pipe_fd[0]);
                run_segment(segment, segment_length, prev_read_fd, pipe_fd[1]);
            }
        }
        else
        {
            // Parent
            child_count++;

            /// 
            if (prev_read_fd != -1)
            {
                close(prev_read_fd);
            }
            if (!(i == length))
            {
                close(pipe_fd[1]);
                prev_read_fd = pipe_fd[0]; /// Next segment reads from this pipe
            }
        }

        start_token_index = i + 1;
    }

    /// Wait for all children
    for (int i = 0; i < child_count; ++i)
    {
        reap();
    }
}

/// Runs one command of a batch
void run_command(Token* tokens, int length, char lwd[])
{
    ///cd
    if (is_cd(tokens, length))
    {
        run_cd(tokens, length, lwd);
    }
    ///host
    else if (is_host(tokens, length))
    {
        run_host(tokens, length, lwd);
    }
    ///join
    else if (is_join(tokens, length))
    {
        run_join(tokens, length, lwd);
    }
    ///Basic, redirected, piped
    else
    {
        launch_program(tokens, length);
    }
}

/// Runs subshell in a child process so nothing inside affects parent shell (e.g cd)
void run_subshell(Token* tokens, int length, char lwd[])
{
    /// Ensures subshell ends with parenthesis
    if (!(tokens[length - 1].type == TOKEN_OP && strcmp(tokens[length - 1].token, ")") == 0))
    {
        fprintf(stderr, "s3: subshell syntax error\n");
        return;
    }

    int rc = fork();
    if (rc < 0)
    {
        fprintf(stderr, "fork failed\n");
        exit(1);
    }
    else if (rc == 0)
    {
        /// Child
        /// The inside is just another batch
        launch_batch(&tokens[1], length - 2, lwd);

        fflush(stdout);
        _exit(0); /// _exit avoids exit() messing with shared stdin when reading from a file
    }
    else
    {
        // Parent
        reap();
    }
}

/// Launches batched commands (separated by ';')
void launch_batch(Token* tokens, int length, char lwd[])
{
    if (!valid_semicolons(tokens, length))
    {
        fprintf(stderr, "s3: semicolon syntax error\n");
        return;
    }

    /// Stack holds parenthesis
    Stack parenthesis_stack = STACK_INIT;
    Token* open;

    /// Ensure parenthesis match (syntax validation)
    for (int i = 0; i < length; ++i)
    {
        if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, "(") == 0)
        {
            if (!stack_push(&parenthesis_stack, &tokens[i]))
            {
                fprintf(stderr, "s3: subshell nested too deep\n");
                return;
            }
        }
        else if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, ")") == 0)
        {
            /// Checks "foo)" and "()"
            if (!stack_pop(&parenthesis_stack, &open) || open == &tokens[i - 1])
            {
                fprintf(stderr, "s3: subshell syntax error\n");
                return;
            }
        }
    }

    /// Checks "(foo"
    if (!stack_is_empty(&parenthesis_stack))
    {
        fprintf(stderr, "s3: subshell syntax error\n");
        return;
    }

    /// Index of first token of the command
    int start_token_index = 0;

    for (int i = 0; i <= length; ++i)
    {
        /// Track whether we are inside a subshell (command splitting)
        if (i != length && tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, "(") == 0)
        {
            stack_push(&parenthesis_stack, &tokens[i]);
        }
        else if (i != length && tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, ")") == 0)
        {
            stack_pop(&parenthesis_stack, &open);
        }

        /// Loop until end of line or a ';' outside a subshell (this denotes a command)
        /// Use less than equal to so a command without a semicolon can still be executed
        if (i != length && !(stack_is_empty(&parenthesis_stack) && command_with_semicolon(&tokens[i], 1)))
        {
            continue;
        }

        /// We have now reached the end of a command
        Token* command = &tokens[start_token_index];
        int command_length = i - start_token_index;

        /// Skip empty command, ';'
        if (command_length > 0 && command[0].type == TOKEN_OP && strcmp(command[0].token, "(") == 0)
        {
            run_subshell(command, command_length, lwd);
        }
        else if (command_length > 0)
        {
            run_command(command, command_length, lwd);
        }

        start_token_index = i + 1;
    }
}

void init_lwd(char lwd[])
{
    getcwd(lwd, MAX_PROMPT_LEN-6);
}

bool is_cd(Token* tokens, int length)
{
    return length > 0 && tokens[0].type == TOKEN_WORD && strcmp(tokens[0].token, "cd") == 0;
}

void run_cd(Token* tokens, int length, char lwd[])
{
    char* target;

    if (length == 1)
    {
        target = getenv("HOME");
    }
    else if (length == 2 && strcmp(tokens[1].token, "-") == 0)
    {
        target = lwd;
    }
    else if (length == 2)
    {
        target = tokens[1].token;
    }
    else
    {
        fprintf(stderr, "cd: too many arguments\n");
        return;
    }

    char prev[MAX_PROMPT_LEN-6];
    getcwd(prev, sizeof(prev));

    if (chdir(target) == -1)
    {
        perror("cd");
    }
    else
    {
        strcpy(lwd, prev);
    }
}

///Redirection functions
bool valid_redirects(Token* tokens, int length)
{
    for (int i = 0; i < length; ++i)
    {
        if (tokens[i].type == TOKEN_OP && (strcmp(tokens[i].token, "<") == 0 || strcmp(tokens[i].token, ">") == 0 || strcmp(tokens[i].token, ">>") == 0))
        {
            /// Ensures redirection is followed by a file
            if (i == length - 1 || tokens[i + 1].type == TOKEN_OP)
            {
                return false;
            }
        }
    }
    return true;
}

///Pipe functions
bool command_with_pipe(Token* tokens, int length)
{
    for (int i = 0; i < length; ++i)
    {
        if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, "|") == 0)
        {
            return true;
        }
    }
    return false;
}

bool valid_pipes(Token* tokens, int length)
{
    for (int i = 0; i < length; ++i)
    {
        if (command_with_pipe(&tokens[i], 1))
        {
            /// Checks "| foo", "foo |", "foo | | bar"
            if (i == 0 || i == length - 1 || command_with_pipe(&tokens[i + 1], 1))
            {
                return false;
            }
        }
    }
    return true;
}


///Batched functions
bool command_with_semicolon(Token* tokens, int length)
{
    for (int i = 0; i < length; ++i)
    {
        if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, ";") == 0)
        {
            return true;
        }
    }
    return false;
}

bool valid_semicolons(Token* tokens, int length)
{
    for (int i = 0; i < length; ++i)
    {
        if (command_with_semicolon(&tokens[i], 1))
        {
            /// Checks "; foo", "foo ;; bar"
            if (i == 0 || (i != length - 1 && command_with_semicolon(&tokens[i + 1], 1)))
            {
                return false;
            }
        }
    }
    return true;
}
