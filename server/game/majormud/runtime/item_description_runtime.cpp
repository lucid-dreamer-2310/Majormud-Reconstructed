#include "item_description_runtime.hpp"
#include "host_text.hpp"

#include "description_methods.hpp"
#include "long_text_methods.hpp"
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

        class TextBlockAdapter final : public wccmmud::TextBlockTable
        {
            public:
                explicit TextBlockAdapter(const DatStore &data) : data_(data)
                {
                }

                bool seekAtOrAfter(std::uint32_t number, std::uint16_t part, wccmmud::TextBlockRecord &record) override
                {
                    return data_.copyTextBlockAtOrAfter(number, part, record);
                }

            private:
                const DatStore &data_;
        };

        class LongTextAdapter final : public wccmmud::LongTextRuntime
        {
            public:
                explicit LongTextAdapter(std::string &output) : output_(output)
                {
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

                void tell_room(std::uint32_t, std::uint32_t, int, int, int, std::uint8_t, std::uint8_t,
                               std::uint8_t) override
                {
                }

                void configurePagination(int, int, int, int, std::string_view) override
                {
                }

                void setTerminalTextSwitch(int, int) override
                {
                }

                void appendFormattedLongText(std::string_view, const char *) override
                {
                    throw std::logic_error("unexpected long-text substitution");
                }

                char lastOutputByte() const override
                {
                    return output_.empty() ? '\0' : output_.back();
                }

            private:
                std::string &output_;
        };

        class ItemDescriptionAdapter final : public wccmmud::ItemRecords, public wccmmud::ItemDescriptionRuntime
        {
            public:
                ItemDescriptionAdapter(const DatStore &data, const ItemDefinition &source) : data_(data)
                {
                    item_.number = static_cast<std::uint32_t>(source.number);
                    copyText(item_.name, source.name);
                    copyText(item_.descriptionAt0CB, source.descriptionFields[0]);
                    copyText(item_.descriptionAt108, source.descriptionFields[1]);
                    copyText(item_.descriptionAt145, source.descriptionFields[2]);
                    copyText(item_.descriptionAt182, source.descriptionFields[3]);
                    copyText(item_.descriptionAt1BF, source.descriptionFields[4]);
                    copyText(item_.descriptionAt1FC, source.descriptionFields[5]);
                    item_.longDescriptionTextAt414 = source.longDescriptionText;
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

                const wccmmud::ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return number == item_.number ? &item_ : nullptr;
                }

                void setTerminalTextSwitch(int, int) override
                {
                }

                void depad(char *field) override
                {
                    depadText(field);
                }

                void displayLongText(std::uint32_t number, const char *substitution) override
                {
                    TextBlockAdapter blocks(data_);
                    LongTextAdapter output(output_);
                    wccmmud::display_LONG_text(number, substitution, blocks, output);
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
                    // Keep the native FILE DESCRIPTION branch active, while making the
                    // missing host-side TFS asset visible in the lightweight runtime.
                    output_ += "The external description file is unavailable.\r";
                }

                std::int16_t sameto(const char *, const char *) override
                {
                    throw std::logic_error("unexpected item-description word match");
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
                    throw std::logic_error("unexpected item-description word skip");
                }

                const char *skpwht(const char *) override
                {
                    throw std::logic_error("unexpected item-description whitespace skip");
                }

                const std::string &output() const
                {
                    return output_;
                }

            private:
                const DatStore &data_;
                wccmmud::ItemRecord item_{};
                TfsTextReader textFile_;
                std::string output_;
        };

    } // namespace

    std::string renderItemDescriptionRaw(const DatStore &data, const ItemDefinition &item)
    {
        ItemDescriptionAdapter adapter(data, item);
        wccmmud::display_item_desc(static_cast<std::uint32_t>(item.number), adapter, adapter);
        return adapter.output();
    }

} // namespace wccmmud::runtime
