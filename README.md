# Custom Linux Mini Shell & Process Manager

A modular, POSIX-compliant interactive Linux shell and `/proc`-backed process manager written from scratch in modern **C++17**.

---

## 1. Project Overview

**Linux Mini Shell (`mini_shell`)** replicates core Unix/Linux terminal behavior—command parsing, process spawning, I/O redirection, multi-stage pipelines, signal handling, environment variables, logical chaining, Tab completion, and live kernel process inspection—using direct POSIX system calls and RAII resource management.

## 2. Problem Statement

Modern developers rely on shells daily without seeing how the OS kernel actually executes commands, connects processes with pipes, prevents zombie processes, isolates background job groups, or reads live process telemetry. This project builds a production-structured shell from first principles to demonstrate practical Linux systems programming, memory safety, and OS architecture.

---

## 3. Features

### Interactive Shell & Parser
- Custom dynamic prompt displaying current directory (`mini-shell@linux:~$ ` with `~` home abbreviation)
- Quote- and escape-aware state-machine tokenizer (`'single quotes'`, `"double quotes"`, `\"`, `\ `, `\\`, empty quotes `""`)
- Environment variable expansion (`$VAR`, `${VAR}`, `$?` exit status) respecting single-quote literal rules
- Built-in commands: `cd` (supports `~` and `-`), `pwd`, `echo [-n]`, `export`, `unset`, `env`, `history [N | clear]`, `clear`, `help`, `exit [code]`
- Interactive `termios` raw-mode `LineEditor`: **Tab** completion (built-ins, `$PATH` executables, files/directories) and **Up/Down arrow** history navigation (automatically falls back to `std::getline` on non-TTY pipes)
- Graceful syntax error reporting and `Ctrl+D` (EOF) handling

### Process Execution, Redirection & Pipelines
- Process creation and lifecycle via `fork()`, `execvp()`, `waitpid()`, `getpid()`, `getppid()`, and `_exit()`
- Foreground and background (`&`) execution with automatic zombie reaping (`WNOHANG | WUNTRACED | WCONTINUED`)
- Full I/O redirection: `<` (stdin), `>` (stdout truncate), `>>` (stdout append), and `2>` (stderr) — including RAII fd save/restore for redirected built-ins
- Arbitrary-length Unix pipelines (`cmd1 | cmd2 | cmd3`) using `pipe()` and `dup2()`, closing unused descriptors immediately to prevent EOF deadlocks
- Logical command chaining with short-circuit evaluation (`&&` and `||`)

### Built-in Linux Process Manager (`/proc`)
- `proc`: List all active processes parsed from `/proc/<pid>` (`PID`, `PPID`, `STATE`, `CPU(s)`, `MEM(KB)`, `NAME`, `COMMAND`)
- `ps [aux]`: Display shell session processes (or all system processes with `aux`, composable in pipes like `ps aux | grep sleep`)
- `procinfo <PID>`: Display detailed process stats (`PID`, `PPID`, `NAME`, `STATE`, `COMMAND`, `THREADS`, `CPU_TIME`, `MEMORY_RSS`, `MEMORY_VSZ`)
- `jobs`: List active background jobs with job IDs and states
- `kill [-SIGNAL] <PID | %jobID>`: Send POSIX signals (defaults to `SIGTERM`; supports numeric or named signals such as `-9`, `-SIGKILL`)
- `wait <PID | %jobID>`: Wait for a background child process or job and return its exit code

### Signal Handling
- Async-signal-safe `sigaction()` handlers using `volatile sig_atomic_t` flags for `SIGINT`, `SIGCHLD`, and `SIGTERM`
- `Ctrl+C` cancels the active input line or foreground process without terminating `mini_shell`
- Background jobs run in isolated process groups via `setpgid()` so `Ctrl+C` does not kill background jobs

---

## 4. Technology Stack

| Component | Technology |
| :--- | :--- |
| **Language** | C++17 (`-std=c++17 -Wall -Wextra -Wpedantic`) |
| **OS Target** | Ubuntu Linux (tested on Ubuntu 24.04) |
| **Compiler** | GCC / G++ 13.3.0 |
| **Build Systems** | GNU Make & CMake (`3.16+`) |
| **System Calls / APIs** | `fork`, `execvp`, `waitpid`, `pipe`, `dup2`, `open`, `close`, `sigaction`, `kill`, `setpgid`, `chdir`, `getcwd`, `opendir`, `readdir`, `termios`, `/proc` |
| **Debugging & Analysis** | GDB & Valgrind (`memcheck`) |

---

## 5. Architecture Diagram

```text
  User Input (TTY / Pipe)
           |
           v
  +-----------------+     SIGINT/SIGCHLD/SIGTERM     +-------------------+
  |   LineEditor    | <----------------------------> |   SignalHandler   |
  | (termios / Tab) |                                +-------------------+
  +-----------------+
           |
           v
  +-----------------+
  |     Parser      | ---> Tokenizes quotes, escapes, $VAR/$?, < > >> 2> | & && ||
  +-----------------+
           |
           v
  +-------------------------------------------------------------------+
  |                             Executor                              |
  |  executeChain (&& / ||) -> executePipeline (pipe + fork + dup2)   |
  +-------------------------------------------------------------------+
         |                                         |
         v                                         v
  +--------------+                        +-----------------------------+
  |   Builtins   |                        | ProcessManager & JobManager |
  | cd, pwd, ... |                        | /proc reader, jobs, kill,   |
  +--------------+                        | wait, procinfo              |
                                          +-----------------------------+
```

See [docs/architecture.md](docs/architecture.md) and [docs/system_calls.md](docs/system_calls.md) for detailed design and kernel internals.

---

## 6. Installation & Compilation

### Prerequisites (Ubuntu / Debian / WSL)
```bash
sudo apt update
sudo apt install -y build-essential gdb valgrind git
# Optional if building with CMake:
sudo apt install -y cmake
```

### Build with Make
```bash
make clean && make
```

### Build with CMake (Optional)
```bash
cmake -S . -B cmake-build
cmake --build cmake-build
ctest --test-dir cmake-build --output-on-failure
```

### Run Automated Test Suites
```bash
make test
```
Runs `parser_tests`, `execution_tests`, and `process_tests`.

### Run the Shell
```bash
./mini_shell
# or: make run
```

---

## 7. Usage Examples & Demo Output

```text
========================================
       LINUX MINI SHELL v1.0
       Custom Process Manager
========================================
Shell PID: 13775 | Parent PID: 13771
Type 'help' for built-in commands.

mini-shell@linux:~$ pwd
/mnt/c/Users/rajsi/OneDrive/Desktop/Custom Linux Mini Shell & Process Manager
mini-shell@linux:~$ export MY_PROJECT=mini_shell
mini-shell@linux:~$ echo "Project: $MY_PROJECT"
Project: mini_shell
mini-shell@linux:~$ ls src | grep cpp | wc -l
9
mini-shell@linux:~$ false && echo skipped || echo "OR fallback worked"
OR fallback worked
mini-shell@linux:~$ sleep 20 &
[1] 2456
mini-shell@linux:~$ jobs
[1] Running sleep 20 & (PID 2456)
mini-shell@linux:~$ procinfo 2456
PID: 2456
PPID: 2400
NAME: sleep
STATE: Sleeping (S)
COMMAND: sleep 20
THREADS: 1
CPU_TIME: 0.00s
MEMORY_RSS: 580 KB
MEMORY_VSZ: 5480 KB
mini-shell@linux:~$ kill 2456
mini-shell@linux:~$ wait 2456
mini-shell@linux:~$ exit
Exiting mini-shell...
```

---

## 8. Supported Commands

| Category | Commands |
| :--- | :--- |
| **Shell Built-ins** | `cd [dir \| ~ \| -]`, `pwd`, `echo [-n] ...`, `history [N \| clear]`, `clear`, `help`, `exit [code]` |
| **Environment** | `export [KEY=VAL]`, `unset <KEY>`, `env`, `$VAR`, `${VAR}`, `$?` |
| **Process Manager** | `proc`, `ps [aux]`, `jobs`, `procinfo <PID>`, `kill [-SIG] <PID \| %job>`, `wait <PID \| %job>` |
| **Operators** | `<`, `>`, `>>`, `2>`, `\|`, `&`, `&&`, `\|\|` |
| **Interactive Keys** | `Tab` (autocomplete), `Up`/`Down` (history), `Ctrl+C` (interrupt), `Ctrl+D` (EOF) |

---

## 9. How Core System Calls Work Internally

- **`fork()`**: Duplicates the calling process using Copy-on-Write (CoW) memory pages, returning `0` in the child and the child's PID in the parent.
- **`execvp()`**: Searches `$PATH` and replaces the child's memory image via `execve()`, keeping redirected descriptors (`0`/`1`/`2`) intact; on error, the child calls `_exit(127)`/`_exit(126)` without flushing parent stdio buffers.
- **`waitpid()`**: Reaps terminated/stopped children (synchronously in foreground, or with `WNOHANG` for background jobs) to remove zombie entries from the kernel process table.
- **`pipe()` & `dup2()`**: `pipe()` creates an in-kernel unidirectional byte stream; `dup2()` wires stage outputs/inputs to `STDOUT_FILENO`/`STDIN_FILENO`, and closing unused pipe write descriptors in the parent ensures downstream readers receive `EOF` instead of deadlocking.
- **Signals (`sigaction()`)**: Handlers set only `volatile sig_atomic_t` flags (strictly async-signal-safe). `SIGINT`/`SIGTERM` omit `SA_RESTART` to interrupt blocked reads promptly, while `SIGCHLD` sets `SA_RESTART`.

---

## 10. Memory Management & Valgrind Results

All dynamic storage uses RAII standard containers (`std::vector`, `std::string`) and scope-bound POSIX resource wrappers (`UniqueFd`, `StdFdRestorer`, `UniqueDir`, `ScopedRawTerminal`), avoiding raw `new`/`delete` and manual `malloc`/`free`.

### Verified Valgrind Runs (`--leak-check=full --show-leak-kinds=all --track-origins=yes`)

| Target | Allocations / Frees | Definitely Lost | In Use at Exit | Errors |
| :--- | :--- | :--- | :--- | :--- |
| `./build/parser_tests` | 187 allocs / 187 frees | `0 bytes` | `0 bytes` (0 blocks) | `0 errors` |
| `./build/process_tests` | 1,636 allocs / 1,636 frees | `0 bytes` | `0 bytes` (0 blocks) | `0 errors` |
| `./mini_shell` (interactive session) | 1,008 allocs / 1,008 frees | `0 bytes` | `0 bytes` (0 blocks) | `0 errors` |

*(Note: In `execution_tests`, the forked child spawned for an invalid command intentionally terminates immediately via `_exit(127)` after `execvp()` fails; Valgrind reports `0 bytes definitely lost` and small inherited stack allocations as `still reachable`, which the Linux kernel reclaims immediately upon `_exit()`.)*

---

## 11. Future Improvements

- `Ctrl+Z` (`SIGTSTP`), `fg`, and `bg` interactive job suspension/resumption
- Persistent command history saved across sessions (`~/.mini_shell_history`)
- Wildcard globbing (`*.cpp`) and subshell parentheses `(cmd1; cmd2)`
- Live CPU percentage calculation across `/proc/stat` sampling intervals in `proc`
