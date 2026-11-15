#include "room_description_runtime.hpp"
#include "host_text.hpp"

#include "description_methods.hpp"
#include "tfs_text_reader.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {

        template <std::size_t Size> void copyText(char (&target)[Size], const std::string &source)
        {
            std::memcpy(target, source.data(), std::min(source.size(), Size - 1));
        }

        [[noreturn]] void unsupportedCallback()
        {
            throw std::logic_error("room description used an unavailable host callback");
        }

        class RoomDescriptionAdapter final : public wccmmud::RoomDescriptionRuntime
        {
            public:
                RoomDescriptionAdapter(const DatStore &data, const RoomDefinition &source) : data_(data)
                {
                    room_.roomType = source.type;
                    room_.shopIdAt440 = static_cast<std::uint32_t>(source.shopNumber);
                    for (std::size_t index = 0; index < source.descriptionFields.size(); ++index)
                    {
                        copyText(room_.descriptionsAt13A[index], source.descriptionFields[index]);
                    }
                }

                wccmmud::RoomRecord &room()
                {
                    return room_;
                }

                const std::string &output() const
                {
                    return output_;
                }

                int currentUser() const override
                {
                    return 0;
                }

                void append(std::string_view text) override
                {
                    output_.append(text);
                }

                void tell_user(int) override
                {
                }

                void clrprf() override
                {
                    output_.clear();
                }

                void setTerminalTextSwitch(int, int) override
                {
                }

                void depad(char *field) override
                {
                    depadText(field);
                }

                wccmmud::ShopRecord *get_shop_data(std::uint32_t number) override
                {
                    if (number != room_.shopIdAt440)
                    {
                        return nullptr;
                    }
                    const auto *source = data_.shop(static_cast<std::int32_t>(number));
                    if (!source)
                    {
                        return nullptr;
                    }
                    shop_ = {};
                    shop_.typeAtCC = source->type;
                    for (std::size_t index = 0; index < source->descriptionFields.size(); ++index)
                    {
                        copyText(shop_.descriptionsAt2C[index], source->descriptionFields[index]);
                    }
                    return &shop_;
                }

                void displayConversionRates(int) override
                {
                    // Host currency rates are not yet configured for bank rooms.
                }

                void displayLongText(std::uint32_t, const char *) override
                {
                    unsupportedCallback();
                }

                void configurePagination(int, int, int, int, std::string_view) override
                {
                }

                bool openTextFile(const char *name) override
                {
                    return textFile_.open(data_.directory(), name);
                }

                bool readTextLine() override
                {
                    return textFile_.readLine();
                }

                int textFileState() const override
                {
                    return textFile_.state();
                }

                std::string_view textLine() const override
                {
                    return textFile_.line();
                }

                bool matchTextPrefix(const char *prefix, std::string_view &suffix) override
                {
                    return textFile_.matchPrefix(prefix, suffix);
                }

                void abortTextFile() override
                {
                    textFile_.abort();
                }

                void internalError(std::string_view, int) override
                {
                    output_ += "The external description file is unavailable.\r";
                }

                std::int16_t sameto(const char *, const char *) override
                {
                    unsupportedCallback();
                }

                std::int16_t sameas(const char *first, const char *second) override
                {
                    while (*first && *second)
                    {
                        const auto left = static_cast<unsigned char>(*first++);
                        const auto right = static_cast<unsigned char>(*second++);
                        if (std::tolower(left) != std::tolower(right))
                        {
                            return 0;
                        }
                    }
                    return *first == *second ? 1 : 0;
                }

                const char *skpwrd(const char *) override
                {
                    unsupportedCallback();
                }

                const char *skpwht(const char *) override
                {
                    unsupportedCallback();
                }

            private:
                const DatStore &data_;
                wccmmud::RoomRecord room_{};
                wccmmud::ShopRecord shop_{};
                TfsTextReader textFile_;
                std::string output_;
        };

    } // namespace

    std::string renderLongRoomDescriptionRaw(const DatStore &data, const RoomDefinition &room)
    {
        RoomDescriptionAdapter adapter(data, room);
        wccmmud::display_LONG_room_desc(&adapter.room(), adapter);
        return adapter.output();
    }

} // namespace wccmmud::runtime
