#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

    class DescriptionFileRuntime : public BufferedGameOutput
    {
        public:
            virtual void configurePagination(int user, int first, int second, int third, std::string_view prompt) = 0;
            virtual bool openTextFile(const char *fileName) = 0;
            virtual bool readTextLine() = 0;
            virtual int textFileState() const = 0;
            virtual std::string_view textLine() const = 0;
            // Matches the prefix against the current TFS record and exposes tfspst.
            virtual bool matchTextPrefix(const char *prefix, std::string_view &suffix) = 0;
            virtual void abortTextFile() = 0;
            virtual void internalError(std::string_view message, int user) = 0;
    };

    class ItemDescriptionRuntime : public DescriptionFileRuntime, public TextPrimitives
    {
        public:
            virtual void setTerminalTextSwitch(int user, int value) = 0;
            virtual void depad(char *field) = 0;
            virtual void displayLongText(std::uint32_t textNumber, const char *suffix) = 0;
            virtual void displayDescFromFile(const char *fileName, const char *prefix, bool firstOnly);
    };

    class RoomDescriptionRuntime : public ItemDescriptionRuntime, public ShopRecords
    {
        public:
            virtual void displayConversionRates(int user) = 0;
    };

    void display_desc_from_file(const char *fileName, const char *prefix, bool firstOnly,
                                DescriptionFileRuntime &runtime);
    void display_item_desc(std::uint32_t itemNumber, ItemRecords &items, ItemDescriptionRuntime &runtime);
    void display_LONG_room_desc(RoomRecord *room, RoomDescriptionRuntime &runtime);

} // namespace wccmmud
