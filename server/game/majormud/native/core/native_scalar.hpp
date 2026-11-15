#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <type_traits>

namespace wccmmud
{

    // A scalar in a semantic view can borrow the corresponding process/user field.
    // This is not a packed-record type. Standalone views own their initial value;
    // copying normally takes a value snapshot and assignment writes the binding.
    // A host-global view can explicitly retain its borrowed binding across copies;
    // unbound copies still own independent values.
    enum class NativeScalarCopy
    {
        snapshot,
        retainBinding
    };

    template <class T, NativeScalarCopy Copy = NativeScalarCopy::snapshot> class NativeScalar
    {
            static_assert(std::is_integral_v<T>, "NativeScalar requires an integer");

        public:
            NativeScalar(T value = {}) noexcept : value_(value)
            {
            }

            NativeScalar(const NativeScalar &other) noexcept
                : value_(other.get()), field_(Copy == NativeScalarCopy::retainBinding ? other.field_ : nullptr)
            {
            }

            NativeScalar &operator=(const NativeScalar &other) noexcept
            {
                if constexpr (Copy == NativeScalarCopy::retainBinding)
                {
                    value_ = other.get();
                    field_ = other.field_;
                }
                else
                {
                    get() = other.get();
                }
                return *this;
            }

            NativeScalar &operator=(T value) noexcept
            {
                get() = value;
                return *this;
            }

            operator T &() noexcept
            {
                return get();
            }

            operator const T &() const noexcept
            {
                return get();
            }

            void bind(T &field) noexcept
            {
                field_ = &field;
            }

            T &get() noexcept
            {
                return field_ ? *field_ : value_;
            }

            const T &get() const noexcept
            {
                return field_ ? *field_ : value_;
            }

        private:
            T value_;
            T *field_ = nullptr;
    };

    // Fixed-size byte fields in semantic views use the same snapshot/binding rules
    // as NativeScalar. This keeps standalone method fixtures self-contained while
    // allowing production views of one native session entry to share storage.
    template <class T, std::size_t Size> class NativeArray
    {
            static_assert(std::is_integral_v<T>, "NativeArray requires an integer element");

        public:
            NativeArray() noexcept = default;

            NativeArray(const NativeArray &other) noexcept
            {
                std::copy_n(other.data(), Size, value_.data());
            }

            NativeArray &operator=(const NativeArray &other) noexcept
            {
                if (this != &other)
                {
                    std::copy_n(other.data(), Size, data());
                }
                return *this;
            }

            void bind(T (&field)[Size]) noexcept
            {
                field_ = field;
            }

            T *data() noexcept
            {
                return field_ ? field_ : value_.data();
            }

            const T *data() const noexcept
            {
                return field_ ? field_ : value_.data();
            }

            static constexpr std::size_t size() noexcept
            {
                return Size;
            }

            T &operator[](std::size_t index) noexcept
            {
                return data()[index];
            }

            const T &operator[](std::size_t index) const noexcept
            {
                return data()[index];
            }

            void fill(const T &value)
            {
                std::fill_n(data(), Size, value);
            }

        private:
            std::array<T, Size> value_{};
            T *field_ = nullptr;
    };

} // namespace wccmmud
