# s3 - a Unix shell in C

## Contents

* [Demo](#demo)
* [Structure](#structure)
* [Building](#building)
* [1. Basic commands](#1-basic-commands)
* [2. Redirection](#2-redirection)
* [3. cd](#3-cd)
* [4. Pipes](#4-pipes)
* [5. Batched commands](#5-batched-commands)
* [6. Subshells](#6-subshells)
* [7. Nested subshells](#7-nested-subshells)
* [Extensions](#extensions)
* [Multiuser extension](#multiuser-extension)

---

## Demo

![Screen Recording](media/multiplayer_terminal.gif)

## Structure

s3 is a multiuser Unix-style shell with a voting system that lets up to 4 people share one shell over TCP.

```
src/
  s3main.c         main loop
  s3.c/            shell functions
  tokeniser.c/.h   tokeniser using a finite state machine approach
  stack.c/.h       stack implementation
  host.c/.h        @host: accepts users, runs commands and votes, shares output
  client.c/.h      @join: sends what you type, prints what the host sends
  session.c/.h     shared user list, command queue, backlog
  protocol.c/.h    absorbs and parses continous bytestreaming according to application protocol
  tcp_helpers.c/.h TCP socket helpers
  vote.c/.h        voting system
  dryrun.c/.h      dryrun of "risky" commands
  constants.h      every constant in one place
media/
  tokeniser_fsm.png
  application_protocol.png
  thread_diagram.png
Makefile
```

## Building

#### Requirements:
* Linux
* gcc
* make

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
| `cd [path]` | that path |

The prompt shows the current directory, built with `getcwd()`:

```bash
[/home/user s3]$ cd txt
[/home/user/txt s3]$ cd -
[/home/user s3]$
```

---

## 4. Pipes

We treat every command line as a pipeline. A plain command is just a pipeline with one segment, so the same code handles plain, redirected and piped commands.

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

---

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

---

## Extensions

### Tokeniser

Instead of splitting on spaces, we pass each line through a tokeniser we built as a finite state machine. It turns the line into a list of tokens, each marked as either a word or an operator (`|`, `;`, `(`, `)`, `<`, `>`, `>>`).

![Tokeniser FSM](media/tokeniser_fsm.png)

It handles:

* single and double quotes, e.g. `echo "a | b"` prints `a | b`
* backslash escapes
* `#` comments
* operators with or without spaces around them, e.g. `cat f|sort`

### Smaller extras

* syntax checks for pipes and redirection
* lines that are too long are rejected cleanly
* Ctrl-D exits the shell

---

## Multiuser extension

`@host` turns s3 into a server and up to 3 other people `@join` it from their own terminals. Everyone shares **one** shell (one current directory, one command at a time). One user, the **OP** user, drives; anyone can propose a command with `@vote`, and it runs only if everyone agrees.

### Tiny Bootup Example

```bash
# terminal 1 (the host)
[/home/user s3]$ @host isam

# terminals 2, 3, ... (same machine: 127.0.0.1, otherwise the host's IP)
[/home/user s3]$ @join 127.0.0.1 jim
```

### Custom Command Table:

| Typed | Who | What it does |
|---|---|---|
| any shell command | op | runs on the host, output goes to everyone |
| `@vote [command]` | anyone | opens a 10 second unanimous vote on the command |
| `@yes` / `@no` | anyone | vote on the open vote (one "no", or silence, rejects it) |
| `@handoff [name]` | op | passes the op seat |
| `@takeback` | host | takes the op seat back at any time |
| `@users` | anyone | lists everyone in the session |
| `exit` / Ctrl-D | anyone | leaves (the host leaving ends the session) |

e.g of voting system
```
[isam - /home/user/s3]$ @vote rm -rf build
+------------------------------+
| Run rm -rf build?            |
| [========|--------|--------] |
| yes 1   no 0   needs 3   10s |
+------------------------------+
! this will remove files
```

### Application protocol

A protocol modelled on IRC (RFC 2812 https://modern.ircdocs.horse/): \
`[:sender] COMMAND [params] [:trailing]`. \
One message per line ending in `\n`. \
A leading `:` marks the sender (only the host adds it when relaying); a `:` before the last parameter means "the rest of the line", so commands containing spaces can be sent.

![Application Protocol](media/application_protocol.png)

Changes we made while building it (not yet in the diagram):

| Message | Change |
|---|---|
| `:[name] JOIN [colour]`, `:[name] CMD [colour] :[command]` | carry the user's colour so every screen colours names the same |
| `DIR :[path]` | the shared directory, sent on join and after every command, for the prompt |
| `ERR_ALREADYREGISTERED` | sent when someone with a name sends `NICK` again |
| `USERS` → `RPL_NAMES :[list]` | the lookup is called `USERS` |
| `VOTE y` / `VOTE n` | no id needed, only one vote can be open at a time |
| `NOTICE :vote [id] passed\|rejected` | used for vote results instead of `POLL_ACCEPTED` / `POLL_REJECTED` |

Not implemented yet: `PING`/`PONG`, `WHOIS`, `GHOST`, `ERR_FORBIDDEN`.

### Threads and shared resources

![Thread diagram](media/thread_diagram.png)

| Thread | Where | Job |
|---|---|---|
| executor (host main thread) | `run_host()` | pops commands off the queue and runs them one at a time + runs votes |
| accept | `accept_thread()` | accepts new users and create a reader for each |
| host_reader (one per user) | `host_reader_thread()` | reads that user's messages and acts on them |
| host_input | `host_input_thread()` | the host's own input |
| client main | `run_join()` | input -> messages to the host |
| client_reader | `client_reader_thread()` | messages from the host → output |

| Shared data | Protected by |
|---|---|
| user list and op (`session.c`) | `lock` (mutex) |
| command queue (`session.c`) | `queue_lock` + condition variable |
| backlog (`session.c`) | `backlog_lock` |
| vote (`vote.c`) | `vote_lock` + condition variable with a deadline |
| client state (`client.c`) | `join_lock` |

### How we built it (chronologically)

1. **Application protocol.** We designed the IRC-style protocol above.

2. **TCP helpers** (`tcp_helpers.c`). We wrote these following *Beej's Guide to Network Programming* (https://www.cs.cornell.edu/~kvikram/HTMLS/MLA/NET.PDF):
   - `tcp_listen(ip, port)`: open listening socket
   - `tcp_accept(fd, addr)`: returns new socket ID for new connection
   - `tcp_connect(ip, port)`: connect to a host
   - `tcp_read(fd, buf, n)`: returns number of bytes read into a buffer
   - `tcp_write(fd, buf, len)`: returns number of bytes sent out (uses MSG_NOSIGNAL prevents SIGPIPE error)

3. **Single-threaded host and client.** Our first `@host` accepted one connection and `@join` connected to it. Allowing two-way communication.

4. **Protocol parser** (`parse_message` in `protocol.c`). Our parser splits a line into sender, command and parameters. This is done by writing `'\0'` over the separators (we avoided `strtok` because it isn't thread-safe and uses global intermemediate values), and handles the `:` trailing parameter. Results go in our `Message` struct.

5. **Handling continous byte stream** (`read_line` in `protocol.c`). TCP is a byte stream: one `recv` can return half a message or several. Our `read_line` buffers bytes per connection and returns one complete line at a time, which is then passed to the parser.

6. **Sessions and reader threads.** We added a session module (`session.c`) that holds the user list behind one mutex. An accept thread spawns a detached/indepedent `host_reader` thread per user.

7. **Two-threaded client.** `@join` runs a sender (input -> socket) on the main thread and a `client_reader` thread (socket -> output), so messages appear immediately. The two share a "session_over" flag protected by a mutex; `pthread_join` makes sure the reader has finished before returning to the s3 prompt.

8. **Command queue and executor (producer–consumer).** Commands are pushed onto a **circular** queue. A single executor thread pops and runs them one at a time, so the shared shell and `cd` behave predictably. The executor sleeps on a condition variable while the queue is empty (inside a `while` loop to prevent sneaker consumer and the wrong wakeup). Producers reject when the queue is full instead of waiting, so we only need one condition variable.

9. **Op seat.** We made it so only the op can run commands. `@handoff`, and `@takeback` for the host, so the seat returns to the host automatically if the op leaves.

10. **Shared output.** For each command, the executor redirects stdout and stderr to a temp file and stdin to `/dev/null`, runs the command, restores the FD's, then sends every output line to all users. We keep our own copies of the host's terminal (`cmd_out`, `cmd_in`).

11. **Backlog.** We keep a 10-line ring buffer, so users who join late see recent output.

12. **Voting.** `@vote [cmd]` lets anyone propose a command, it runs only if everyone agrees within 10 seconds. The executor waits on a condition variable with a deadline (`pthread_cond_timedwait`) while each `@yes`/`@no` signals it. Our small `dry_run` warns when a vote would remove or move files (this is implemented so there is room for meaningful expansion for "risky" commands in the future).

13. **Quality of life.** We gave each user a colour; prompts look like a normal terminal (`[name - dir]$`, with the directory kept in sync across users). ASCII vote boxes. Background output always starts on a clean line. The host and clients show the same error words.

### Fun suggestions to try when running 

```
// Start, and nickname errors (T1 denoting terminal 1)
T1: @host isam
T2: @join 127.0.0.1 jim
T3: @join 127.0.0.1 jim        ← ERR_NICKNAMEINUSE, back to normal s3
T3: @join 127.0.0.1 bad!       ← ERR_ERRONEUSNICKNAME
T3: @join 127.0.0.1 sara

// Shared shell (isam is op)
T1: mkdir -p /tmp/demo ; cd /tmp/demo     ← everyone's prompt changes dir
T1: echo 'it'\''s' > a.txt ; cat a.txt
T1: echo "a | b" | tr a A
T1: (echo ")")
T1: ls | wc -l

// Late joiner gets the backlog
T4: @join 127.0.0.1 tom        ← sees the earlier output replayd
T4: @users

// A non-op can't run commands
T2: ls                          ← ERR_NOTOP

// Vote passes (the proposer counts as a yes; it needs all 4)
T3: @vote touch b.txt           ← vote box on every screen
T1: @yes
T2: @yes
T4: @yes                        ← passed, runs, everyone sees output

// Vote rejected by one "no", with the dry-run warning
T2: @vote rm a.txt              ← "this will remove files"
T4: @no                         ← rejected immediately

// Vote times out, and double voting
T4: @vote mv a.txt c.txt        ← "this will move files"
T2: @yes
T2: @yes                        ← ERR_NOSUCHPOLL
(wait 10s)                      ← rejected

// OP handoff
T1: @handoff nobody             ← ERR_NOSUCHNICK
T1: @handoff jim                ← everyone sees jim is op
T2: ls                          ← now works
T3: @handoff tom                ← ERR_NOTOP
T2: @takeback                   ← ERR_NOTOP (only the host can take it back)
T1: @takeback                   ← isam is op again

Additional: To show the session limit, open a 5th terminal run @join 127.0.0.1 extra. It gets ERR_SESSIONFULL.
```

### Limitations

* at most 4 users (host included)
* interactive programs like `vim` or `top` don't work in a session
* output arrives when a command finishes, not while it runs
* playing across different machines needs them on the same network; under WSL the host needs mirrored networking (or port forwarding) to accept connections from other PCs

### Future work

* A ping monitor to remove frozen users
* Ghost typing: see what others are typing live, with the op pulling suggestions in using Tab (needs raw terminal mode)
* Live output while a command runs
* A session log file in `logs/` and an `@xray` live thread view
* `@whois`, and blocking unknown `@` commands
* Automatic votes for risky commands (`rm`, `mv`, ...) using a risk table
* Shell: multiple redirection and command history
