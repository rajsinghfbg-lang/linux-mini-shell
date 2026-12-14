#include "SignalHandler.hpp"

#include <cerrno>
#include <cstring>
#include <iostream>

namespace {

volatile sig_atomic_t g_sigintFlag = 0;
volatile sig_atomic_t g_sigchldFlag = 0;
volatile sig_atomic_t g_sigtermFlag = 0;

void handleSigint(int /*sig*/) {
    g_sigintFlag = 1;
}

void handleSigchld(int /*sig*/) {
    g_sigchldFlag = 1;
}

void handleSigterm(int /*sig*/) {
    g_sigtermFlag = 1;
}

bool installHandler(int signum, void (*handler)(int), int flags) {
    struct sigaction sa {};
    sa.sa_handler = handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = flags;
    if (sigaction(signum, &sa, nullptr) != 0) {
        std::cerr << "mini-shell: sigaction(" << signum << ") failed: "
                  << std::strerror(errno) << '\n';
        return false;
    }
    return true;
}

} // namespace

void SignalHandler::installShellHandlers() {
    // Do NOT set SA_RESTART on SIGINT/SIGTERM so blocking read/getline returns EINTR promptly.
    installHandler(SIGINT, handleSigint, 0);
    installHandler(SIGTERM, handleSigterm, 0);

    // SA_RESTART on SIGCHLD keeps interactive input uninterrupted when background jobs end.
    installHandler(SIGCHLD, handleSigchld, SA_RESTART);
}

void SignalHandler::resetForChild() {
    struct sigaction sa {};
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGQUIT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGCHLD, &sa, nullptr);
}

bool SignalHandler::consumeSigint() {
    if (g_sigintFlag != 0) {
        g_sigintFlag = 0;
        return true;
    }
    return false;
}

void SignalHandler::clearSigint() {
    g_sigintFlag = 0;
}

bool SignalHandler::consumeSigchld() {
    if (g_sigchldFlag != 0) {
        g_sigchldFlag = 0;
        return true;
    }
    return false;
}

bool SignalHandler::sigtermReceived() {
    return g_sigtermFlag != 0;
}

void SignalHandler::resetFlags() {
    g_sigintFlag = 0;
    g_sigchldFlag = 0;
    g_sigtermFlag = 0;
}
