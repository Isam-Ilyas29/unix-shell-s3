#include "s3.h"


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
    exit(1);
}

void child_with_input_redirect(char* argv[], char file[])
{
    int fd = open(file, O_RDONLY);

    if (fd == -1)
    {
        perror("open");
        exit(1);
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
        exit(1);
    }

    dup2(fd, STDOUT_FILENO);
    close(fd);
    child(argv);
}

void launch_program(Token* tokens, int length)
{
    /// Implement this function:

    /// fork() a child process.
    /// In the child part of the code,
    /// call child(args, argv)
    /// For reference, see the code in lecture 2.

    /// Handle the 'exit' command;
    /// so that the shell, not the child process,
    /// exits.

    if (length > 0 && strcmp(tokens[0].token, "exit") == 0)
    {
        exit(0);
    }

    int rc = fork();
    if (rc < 0)
    {
        // Error
        fprintf(stderr, "fork failed\n");
        exit(1);
    }
    else if (rc == 0)
    {
        // Child
        char* argv[MAX_ARGS];
        tokens_to_argv(tokens, length, argv);
        child(argv);
    }
    else
    {
        // Parent
    }
}

///
bool command_with_redirection(Token* tokens, int length)
{
    for (int i = 0; i < length; ++i)
    {
        if (tokens[i].type == TOKEN_OP && (strcmp(tokens[i].token, "<") == 0 || strcmp(tokens[i].token, ">") == 0 || strcmp(tokens[i].token, ">>") == 0))
        {
            return true;
        }
    }
    return false;
}

///
void launch_program_with_redirection(Token* tokens, int length)
{
    if (length > 0 && strcmp(tokens[0].token, "exit") == 0)
    {
        exit(0);
    }

    int rc = fork();
    if (rc < 0)
    {
        // Error
        fprintf(stderr, "fork failed\n");
        exit(1);
    }
    else if (rc == 0)
    {
        // Child
        char* argv[MAX_ARGS];
        for (int i = 0; i < length; ++i)
        {   
            if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, "<") == 0)
            {
                char *file = tokens[i + 1].token;
                tokens_to_argv(tokens, i, argv);
                child_with_input_redirect(argv, file);
            }
            else if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, ">") == 0)
            {   
                char *file = tokens[i + 1].token;
                tokens_to_argv(tokens, i, argv);
                child_with_output_redirect(argv, file, false);
            }
            else if (tokens[i].type == TOKEN_OP && strcmp(tokens[i].token, ">>") == 0)
            {
                char *file = tokens[i + 1].token;
                tokens_to_argv(tokens, i, argv);
                child_with_output_redirect(argv, file, true);
            }
        }
        tokens_to_argv(tokens, length, argv);
        child(argv);
    }
    else
    {
        // Parent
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

///

