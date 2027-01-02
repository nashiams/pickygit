#pragma once
#include <span>

#include "core/group/group.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
Links name_links(std::span<const ChangedFile> files, std::span<const Texts> texts,
                 const Sample& sample);
Plan cut(std::span<const ChangedFile> files, std::span<const Texts> texts,
         const Documents& documents, const Links& links, const Plan& whole);
}
