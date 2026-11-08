#pragma once

#include <stdexcept>

namespace wccmmud::runtime
{
// Host integration failure, distinct from a recovered game rejection. The
// transport can report this without changing native flags or rolling back
// partial game operations. It is never an original MajorMUD output string.
class NativeDependencyError : public std::logic_error
{
    public:
        using std::logic_error::logic_error;
};
} // namespace wccmmud::runtime
