#include <cstdlib>
#include <variant>

#include "core/base.hpp"
#include "tui/tui.hpp"

bool binary_streams();

int main() {
  const bool binary = binary_streams();
  PICKYGIT_ASSERT(binary);
  return pickygit::review({}, [](pickygit::State state, const pickygit::Action& action) {
    if (std::holds_alternative<pickygit::Step>(action)) {
      std::abort();
    }
    PICKYGIT_ASSERT(state.plan.size() == 1);
    return state;
  });
}
