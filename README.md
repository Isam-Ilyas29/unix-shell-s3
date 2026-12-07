# s3 - a Unix shell in C

## Contents

* [Structure + Building/Running](#structure-+-building/running)
* [1. Basic commands](#1-basic-commands)
* [2. Redirection](#2-redirection)
* [3. cd](#3-cd)
* [4. Pipes](#4-pipes)
* [5. Batched commands](#5-batched-commands)
* [6. Subshells](#6-subshells)
* [7. Nested subshells](#7-nested-subshells)
* [Extras](#extras)

---

## Structure + Building/Running

s3 is a small Unix-style shell written in C.

### Project layout

```
src/
  s3main.c       main loop
  s3.c           shell functions
  s3.h           declarations and constants
  tokeniser.c    splits a line into tokens
  tokeniser.h
media/
  tokeniser_fsm.png
Makefile
```

---

## Building and running

```bash
make          # builds into build/s3 and runs it
make clean    # removes build/
```

---

## 1. Basic commands

* `launch_program()` forks a child for the command
* `child()` replaces the child with the program using `execvp()`
* the shell waits for the child to finish before showing the next prompt
* `exit` quits the shell

```bash
[/home/user s3]$ ls -l
[/home/user s3]$ grep -n burn txt/phrases.txt
[/home/user s3]$ exit
```

---

## 2. Redirection

| Operator | What it does |
|---|---|
| `>` | write output to a file (overwrites it) |
| `>>` | append output to a file |
| `<` | read input from a file |

* `child_with_output_redirect()` and `child_with_input_redirect()` open the file and use `dup2()` to point stdout/stdin at it
* `valid_redirects()` rejects lines like `echo hi >` before anything runs

```bash
[/home/user s3]$ sort txt/phrases.txt > txt/sorted.txt
[/home/user s3]$ cal -y >> txt/calendar.txt
[/home/user s3]$ grep June < txt/calendar.txt
```

---

## 3. cd

`cd` runs inside the shell itself (not a child), otherwise the directory change would be lost when the child exits.

* `is_cd()` detects the command
* `run_cd()` calls `chdir()`
* `init_lwd()` stores the starting directory so `cd -` works

| Command | Goes to |
|---|---|
| `cd` | home directory |
| `cd -` | previous directory |
| `cd <path>` | that path |

The prompt shows the current directory, built with `getcwd()`:

```bash
[/home/user s3]$ cd txt
[/home/user/txt s3]$ cd -
[/home/user s3]$
```

---

## 4. Pipes

Every command line is treated as a pipeline. A plain command is just a pipeline with one segment, so the same code handles plain, redirected and piped commands.

* `launch_program()` splits the tokens on `|`, creates a pipe between each pair of commands and forks one child per segment
* `run_segment()` connects the pipe ends to stdin/stdout with `dup2()`, applies any redirection, then runs the command
* `valid_pipes()` rejects lines like `ls |` or `| wc`
* the shell waits for every child in the pipeline

Pipes are connected before redirection, so a redirect in the middle of a pipeline overrides the pipe (same as bash).

```bash
[/home/user s3]$ cat txt/phrases.txt | sort > txt/sorted.txt
[/home/user s3]$ tr a-z A-Z < txt/phrases.txt | grep BURN | sort | wc -l
```

---

## 5. Batched commands

Commands separated by `;` run one after another. Each one runs even if the previous one failed.

* `launch_batch()` splits the tokens on `;` and runs each command in order
* `run_command()` runs one command, either `cd` in the shell or anything else through `launch_program()`
* `valid_semicolons()` rejects lines like `; ls` or `ls ;; pwd` (a trailing `;` is allowed)

```bash
[/home/user s3]$ mkdir results ; cat txt/phrases.txt | sort | tac > results/rev_sort_phr.txt ; echo "Processing complete."
[/home/user s3]$ cd txt ; ls ; cd -
```

## 6. Subshells

Commands in `( )` run in a child process, so changes inside them (like `cd`) don't affect the main shell.

* `launch_batch()` checks every `(` has a matching `)` before anything runs, using a stack (`stack.h`)
* `;` inside brackets belongs to the subshell, so the batch only splits on `;` outside them
* `run_subshell()` forks a child, which runs the commands inside the brackets through `launch_batch()`
* the child exits with `_exit()` so it doesn't disturb the parent's stdin
* lines like `(ls`, `()` or `(ls) pwd` are rejected

```bash
[/home/user s3]$ (cd txt ; ls) ; pwd
phrases.txt
/home/user
```

---

## 7. Nested subshells

Nesting needs no extra code. The inside of a subshell is just another batch, so a `(` inside it goes back through `run_subshell()` and gets its own child process.

```bash
[/home/user s3]$ (cd txt ; (cd .. ; pwd) ; pwd) ; pwd
/home/user
/home/user/txt
/home/user
```

## Extensions

### Tokeniser

Instead of splitting on spaces, each line goes through a tokeniser built as a finite state machine. It turns the line into a list of tokens, each marked as either a word or an operator (`|`, `;`, `(`, `)`, `<`, `>`, `>>`).

![Tokeniser FSM](media/tokeniser_fsm.png)

It handles:

* single and double quotes, e.g. `echo "a | b"` prints `a | b`
* backslash escapes
* `#` comments
* operators with or without spaces around them, e.g. `cat f|sort`

### - syntax checks for pipes and redirection
### - lines that are too long are rejected cleanly
### - Ctrl-D exits the shell

### Networking (in progress)

Custom application protocol (based of IRC):

![Application Protocol](media/application_protocol.png)

It handles:

* @vote [command]
* @handoff [name]
* @takeback
* @xray
* @users
* @whois [name]

### - TODO: Multiple redirection
### - TODO: Command history
