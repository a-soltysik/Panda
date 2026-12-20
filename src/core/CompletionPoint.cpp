#include <panda/submission/CompletionPoint.hpp>

namespace panda::submission
{
CompletionPoint::CompletionPoint() = default;

auto CompletionPoint::isValid() const noexcept -> bool
{
    return _contextId != 0 && _value != 0;
}
}
