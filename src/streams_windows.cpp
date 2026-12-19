#include <fcntl.h>
#include <io.h>

#include <cstdio>

namespace {
bool binary(int handle) { return handle < 0 || _setmode(handle, _O_BINARY) != -1; }
}

bool binary_streams() {
  const bool out = binary(_fileno(stdout));
  const bool err = binary(_fileno(stderr));
  return out && err;
}
