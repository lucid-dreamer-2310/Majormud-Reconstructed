#pragma once
#include <iterator>

namespace wccmmud::runtime
{
    // Selection only: callers own positioning, key normalization and error codes.
    template <class Index, class Key> auto select_record_key(Index &index, int operation, Key key)
    {
        if (operation == 12)
        {
            return index.begin();
        }
        if (operation == 13)
        {
            return index.empty() ? index.end() : std::prev(index.end());
        }
        if (operation == 5)
        {
            return index.find(key);
        }
        if (operation == 6 || operation == 8)
        {
            return index.upper_bound(key);
        }
        if (operation == 9)
        {
            return index.lower_bound(key);
        }
        auto found = operation == 11 ? index.upper_bound(key) : index.lower_bound(key);
        return found == index.begin() ? index.end() : std::prev(found);
    }
} // namespace wccmmud::runtime
