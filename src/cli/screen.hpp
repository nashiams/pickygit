#pragma once
#include "app/session.hpp"
#include "core/base.hpp"
namespace pickygit {
Result<int> open_screen(Session session, bool applies);
}
