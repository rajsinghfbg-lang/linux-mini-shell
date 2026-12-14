# Linux System Calls Reference

This document explains how the core POSIX and Linux system calls used in `mini_shell` work internally inside the kernel.

## 1. Process Creation & Execution (`fork`, `execvp`, `waitpid`, `_exit`)

### `fork()`
- Creates a new child process by duplicating the calling process's address space, file descriptor table, and signal dispositions.
- Linux uses **Copy-on-Write (CoW)**: parent and child initially share physical memory pages marked read-only; pages are copied only if either process writes to them.
- Returns `0` in the child, the child's positive PID in the parent, or `-1` on error.

### `execvp(file, argv)`
- Searches directories listed in `$PATH` (unless `file` contains `/`) and replaces the current process's code, data, heap, and stack with the target executable via `execve(2)`.
- Open file descriptors (such as redirected `0`, `1`, `2`) remain open across `execvp()`, allowing I/O redirection and pipelines to work seamlessly.
- Never returns on success. On failure, the child logs `errno` and calls `_exit(127)` (or `_exit(126)` on `EACCES`) rather than `exit()` so parent stdio buffers are not flushed twice and the child never returns into the shell loop.

### `waitpid(pid, &status, options)`
- Suspends or polls for child state changes (`WNOHANG` returns immediately if no child has changed state; `0` blocks until termination).
- Reaping removes the child's entry from the kernel process table, preventing **zombie (`Z`) processes**.
- Macros `WIFEXITED(status)` / `WEXITSTATUS(status)` and `WIFSIGNALED(status)` / `WTERMSIG(status)` decode normal exits and signal terminations.

### `getpid()`, `getppid()`, and `setpgid()`
- `getpid()` and `getppid()` identify the running process and its parent.
- `setpgid()` places background jobs (`&`) into their own process group so terminal `SIGINT` (`Ctrl+C`) affects only the foreground process group.

---

## 2. File Descriptors & I/O Redirection (`open`, `dup2`, `close`)

Every process maintains a per-process file descriptor table where `0` = `stdin`, `1` = `stdout`, and `2` = `stderr`.
- `open(path, flags, mode)` opens or creates a file (`O_RDONLY`, `O_WRONLY | O_CREAT | O_TRUNC`, or `O_APPEND`) with mode `0644` and returns the lowest unused file descriptor.
- `dup2(oldfd, newfd)` atomically closes `newfd` (if open) and duplicates `oldfd` onto `newfd` so both point to the same kernel open-file description.
- `close(fd)` releases the temporary descriptor immediately after `dup2()` to avoid exhausting the process descriptor limit.

---

## 3. Inter-Process Communication (`pipe`)

- `pipe(pipefd)` allocates an in-memory unidirectional kernel ring buffer with read descriptor `pipefd[0]` and write descriptor `pipefd[1]`.
- In an `N`-stage pipeline, stage `i` reads from the previous pipe's read end (`STDIN_FILENO`) and writes to the next pipe's write end (`STDOUT_FILENO`).
- **Deadlock prevention**: The parent immediately closes unused read/write pipe ends after each `fork()`. Downstream readers receive `EOF` (`read()` returns `0`) only when **all** processes holding the write end have closed it.

---

## 4. Signals (`sigaction`, `kill`)

- `sigaction()` installs deterministic POSIX signal handlers for `SIGINT`, `SIGCHLD`, and `SIGTERM`.
- Handlers are strictly **async-signal-safe**: they update only `volatile sig_atomic_t` flags (never calling `malloc`, `std::cout`, or `waitpid` inside the handler).
- `SIGINT` and `SIGTERM` omit `SA_RESTART` so blocking input wakes up immediately (`EINTR`), whereas `SIGCHLD` sets `SA_RESTART`.
- Forked children reset handlers back to `SIG_DFL` via `SignalHandler::resetForChild()`.
- `kill(pid, sig)` delivers signals such as `SIGTERM` or `SIGKILL` to processes or process groups.

---

## 5. Linux `/proc` Filesystem & Directory APIs (`opendir`, `readdir`, `closedir`)

- `/proc` is a virtual filesystem (`procfs`) exposing kernel process structures as readable files:
  - `/proc/<pid>/stat`: PID, `(comm)` process name (parsed between first `(` and last `)` to handle spaces/parentheses), single-char state (`R`/`S`/`D`/`Z`/`T`), PPID, CPU ticks (`utime + stime`), threads, virtual memory, and RSS pages.
  - `/proc/<pid>/status`: `VmRSS`, `VmSize`, and `Threads`.
  - `/proc/<pid>/cmdline`: null-delimited command arguments.
- `ProcessManager` traverses numeric entries in `/proc` using `opendir()` / `readdir()` wrapped in an RAII `UniqueDir` guard.

---

## 6. Terminal & Environment APIs (`termios`, `chdir`, `getcwd`, `setenv`)

- `tcgetattr()` / `tcsetattr(..., TCSANOW, ...)` switch interactive TTY input between canonical and raw byte-at-a-time mode for Tab completion and Up/Down history navigation while preserving queued/pasted characters.
- `chdir()`, `getcwd()`, `setenv()`, and `unsetenv()` run directly inside the shell process so directory and environment changes persist across commands.
