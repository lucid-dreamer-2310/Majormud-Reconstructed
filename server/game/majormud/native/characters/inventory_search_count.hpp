#pragma once

#include <limits>
#include <optional>
#include <stdexcept>

namespace wccmmud
{

    static_assert(sizeof(int) == 4 && std::numeric_limits<int>::digits == 31,
                  "Native inventory match counts require signed 32-bit int");

    class InventorySearchCountUnavailable : public std::runtime_error
    {
        public:
            InventorySearchCountUnavailable()
                : std::runtime_error(
                      "find_item_in_inventory needs an observed input count; execute_input leaves EBP-0x28 unwritten")
            {
            }
    };

    // An owned unknown/observed frame slot, or a live view of the legacy int*.
    // Binding never dereferences. The search performs its native pointer guards
    // before read(), and each bound read/write observes aliases and callbacks.
    class InventorySearchCount
    {
        public:
            InventorySearchCount() = default;

            explicit InventorySearchCount(int value) : owned_(value)
            {
            }

            static InventorySearchCount bind(int *value)
            {
                InventorySearchCount count;
                count.bound_ = true;
                count.pointer_ = value;
                return count;
            }

            bool isNull() const
            {
                return bound_ && pointer_ == nullptr;
            }

            int read() const
            {
                if (bound_)
                {
                    if (!pointer_)
                    {
                        throw std::logic_error("Null inventory count read before native guard");
                    }
                    return *pointer_;
                }
                if (!owned_)
                {
                    throw InventorySearchCountUnavailable();
                }
                return *owned_;
            }

            void write(int value)
            {
                if (bound_)
                {
                    if (!pointer_)
                    {
                        throw std::logic_error("Null inventory count write before native guard");
                    }
                    *pointer_ = value;
                }
                else
                {
                    owned_ = value;
                }
            }

        private:
            bool bound_ = false;
            int *pointer_ = nullptr;
            std::optional<int> owned_;
    };

} // namespace wccmmud
