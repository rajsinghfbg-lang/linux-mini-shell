# Architecture Overview

## 1. Modular Design

The **Custom Linux Mini Shell & Process Manager** is structured into single-responsibility C++17 modules:

```text
+-----------------------------------------------------------------------+
|                              main.cpp                                 |
+-----------------------------------------------------------------------+
                                   |
                                   v
+-----------------------------------------------------------------------+
|                               Shell                                   |
|  - Installs SignalHandler                                             |
|  - Renders dynamic prompt (mini-shell@linux:<cwd>$)                   |
|  - Reads input via LineEditor                                         |
|  - Reaps finished jobs via JobManager                                 |
+-----------------------------------------------------------------------+
       |                     |                          |
       v                     v                          v
+--------------+     +---------------+          +----------------+
|  LineEditor  |     |    Parser     |          | SignalHandler  |
| - termios    |     | - State-based |          | - sigaction()  |
|   raw mode   |     |   tokenizer   |          | - SIGINT       |
| - Tab match  |     | - $VAR / $?   |          | - SIGCHLD      |
| - Up/Down    |     | - < > >> 2>   |          | - SIGTERM      |
|   history    |     | - | & && ||   |          +----------------+
+--------------+     +---------------+
                             |
                             v
+-----------------------------------------------------------------------+
|                              Executor                                 |
|  - executeChain()    : short-circuits && and ||                       |
|  - executePipeline() : streams pipe() + fork() + dup2() across stages |
|  - executeSingle()   : fork() + applyRedirections() + execvp()        |
|  - executeInShell()  : runs built-ins with RAII StdFdRestorer         |
+-----------------------------------------------------------------------+
            |                                         |
            v                                         v
+------------------------+              +-------------------------------+
|       Builtins         |              |    ProcessManager & JobMgr    |
| - cd, pwd, echo, help  |              | - Reads /proc/<pid>/{stat,    |
| - clear, exit, history |              |   status,cmdline}             |
| - export, unset, env   |              | - proc, ps, procinfo, kill,   |
+------------------------+              |   jobs, wait                  |
                                        +-------------------------------+
```

## 2. Command Execution Lifecycle

1. **Prompt & Reap**: Before every prompt, `Shell::checkBackgroundProcesses()` consumes any pending `SIGCHLD` flag and calls `JobManager::reapFinishedJobs(true)` using `waitpid(-1, &status, WNOHANG | WUNTRACED | WCONTINUED)` so finished background jobs never become zombies.
2. **Input Reading**: `LineEditor::readLine()` checks `isatty(STDIN_FILENO)`:
   - Interactive TTY: enables raw `termios` (`TCSANOW`) via RAII `ScopedRawTerminal` for Tab completion and Up/Down history navigation.
   - Non-TTY / piped input: reads directly via `std::getline()` and recovers cleanly from `EINTR` on `SIGINT`.
3. **Tokenization & Parsing**: `Parser::parse()` runs a character-level finite state machine (`NONE`, `SINGLE`, `DOUBLE` quote states), expands `$VAR`/`${VAR}`/`$?` (respecting single-quote literalness), splits operators (`<`, `>`, `>>`, `2>`, `|`, `&`, `&&`, `||`), validates syntax, and emits a `ParseResult` containing `chain` of `PipelineEntry` items.
4. **Execution**:
   - `Executor::executeChain()` evaluates each `PipelineEntry` using `&&` (`status == 0`) and `||` (`status != 0`) short-circuit logic.
   - Single-stage built-ins/process commands run inside the shell process (wrapped in `StdFdRestorer` if redirected) so `cd`, `export`, `unset`, `exit`, `jobs`, and `wait` modify/inspect shell state directly.
   - External commands and multi-stage pipelines use `pipe()`, `fork()`, `SignalHandler::resetForChild()`, `setpgid()` (for `&` background isolation), `dup2()`, `applyRedirections()`, and `execvp()`.

## 3. RAII Resource Ownership

All OS resources are owned by deterministic scope-bound RAII wrappers instead of manual cleanup:
- `UniqueFd` (`src/Executor.cpp`): owns POSIX `int` file descriptors and calls `close()` on scope exit.
- `StdFdRestorer` (`src/Executor.cpp`): duplicates `STDIN_FILENO`/`STDOUT_FILENO`/`STDERR_FILENO` before redirected built-ins and restores them via `dup2()` on destruction.
- `UniqueDir` (`src/ProcessManager.cpp`, `src/LineEditor.cpp`): owns `DIR*` handles and calls `closedir()` on scope exit.
- `ScopedRawTerminal` (`src/LineEditor.cpp`): saves `struct termios` and restores canonical terminal settings with `tcsetattr(..., TCSANOW, ...)` on destruction.
