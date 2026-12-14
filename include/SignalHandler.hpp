#ifndef SIGNAL_HANDLER_HPP
#define SIGNAL_HANDLER_HPP

#include <csignal>

/**
 * @brief Async-signal-safe POSIX signal manager for mini_shell.
 *
 * Uses sigaction() and volatile sig_atomic_t flags so signal handlers never
 * call non-async-signal-safe functions (like malloc or std::cout).
 */
class SignalHandler {
public:
    /**
     * @brief Installs shell handlers for SIGINT, SIGCHLD, and SIGTERM.
     */
    static void installShellHandlers();

    /**
     * @brief Restores default signal dispositions (SIG_DFL) in forked child processes.
     */
    static void resetForChild();

    /**
     * @brief Returns true if SIGINT was received since the last check/reset.
     */
    static bool consumeSigint();

    /**
     * @brief Clears any pending SIGINT flag before blocking on input.
     */
    static void clearSigint();

    /**
     * @brief Returns true if SIGCHLD was received since the last check.
     */
    static bool consumeSigchld();

    /**
     * @brief Returns true if SIGTERM was received.
     */
    static bool sigtermReceived();

    /**
     * @brief Resets all internal signal flags (useful in unit tests).
     */
    static void resetFlags();
};

#endif // SIGNAL_HANDLER_HPP
