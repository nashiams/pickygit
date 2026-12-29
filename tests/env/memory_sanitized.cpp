#include "fixture.hpp"
extern "C" void __sanitizer_purge_allocator();
namespace pickygit {
void release_freed_memory() { __sanitizer_purge_allocator(); }
}
