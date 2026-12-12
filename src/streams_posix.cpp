#include <signal.h>

bool binary_streams() {
  sigset_t blocked{};
  return sigemptyset(&blocked) == 0 && sigaddset(&blocked, SIGPIPE) == 0 &&
         pthread_sigmask(SIG_BLOCK, &blocked, nullptr) == 0;
}
