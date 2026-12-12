#include <csignal>

bool binary_streams() { return std::signal(SIGPIPE, SIG_IGN) != SIG_ERR; }
