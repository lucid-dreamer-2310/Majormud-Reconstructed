#pragma once

#include <optional>
#include <stdexcept>

namespace wccmmud
{

    // The original entry leaves two stack slots unwritten. An adapter may know
    // their backing bytes, or leave them unknown until native control flow writes
    // them. Unknown is distinct from an observed zero or null pointer.
    class NoTargetCastFrameUnavailable : public std::runtime_error
    {
        public:
            explicit NoTargetCastFrameUnavailable(int offset)
                : std::runtime_error(offset == -0x74 ? "cast_no_target needs observed entry stack bytes at EBP-0x74"
                                                     : "cast_no_target needs an observed entry pointer at EBP-0x14"),
                  offset(offset)
            {
            }

            const int offset;
    };

    template <class T, int Offset> class NoTargetCastFrameSlot
    {
        public:
            NoTargetCastFrameSlot() = default;

            NoTargetCastFrameSlot(T value) : value_(value)
            {
            }

            NoTargetCastFrameSlot &operator=(T value)
            {
                value_ = value;
                return *this;
            }

            T read() const
            {
                if (!value_)
                {
                    throw NoTargetCastFrameUnavailable(Offset);
                }
                return *value_;
            }

            T &reference()
            {
                if (!value_)
                {
                    throw NoTargetCastFrameUnavailable(Offset);
                }
                return *value_;
            }

            operator T() const
            {
                return read();
            }

        private:
            std::optional<T> value_;
    };

} // namespace wccmmud
