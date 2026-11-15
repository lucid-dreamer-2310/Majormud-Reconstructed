#include "description_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto whiteText = "\x1b[[\x1b[37m| \b \b \b]";

        void appendDescriptionField(char *field, ItemDescriptionRuntime &runtime)
        {
            if (*field == '\0')
            {
                return;
            }
            runtime.depad(field);
            runtime.append(field);
            runtime.append(" ");
        }

    } // namespace

    // 00439598. The native TFS reader counts every record, but only state-three
    // records contribute visible lines.
    void display_desc_from_file(const char *fileName, const char *prefix, bool firstOnly,
                                DescriptionFileRuntime &runtime)
    {
        runtime.configurePagination(runtime.currentUser(), 0, -19, 22, "Hit any key to continue...");
        if (!runtime.openTextFile(fileName))
        {
            const int user = runtime.currentUser();
            runtime.internalError(std::string("Can't display gang house file ") + fileName, user);
            return;
        }

        bool stop = false;
        bool foundPrefix = false;
        int recordsRead = 0;
        while (!stop && recordsRead < 500 && runtime.readTextLine())
        {
            ++recordsRead;
            if (runtime.textFileState() != 3)
            {
                continue;
            }

            if (!prefix)
            {
                runtime.appendStringCarriageReturn(runtime.textLine().data());
                stop = firstOnly;
                continue;
            }

            std::string_view suffix;
            if (runtime.matchTextPrefix(prefix, suffix))
            {
                foundPrefix = true;
                runtime.appendStringCarriageReturn(suffix.data());
                stop = firstOnly;
            }
            else if (foundPrefix)
            {
                stop = true;
            }
        }

        if (stop || recordsRead >= 500)
        {
            runtime.abortTextFile();
        }
        runtime.tell_user(runtime.currentUser());
    }

    void ItemDescriptionRuntime::displayDescFromFile(const char *fileName, const char *prefix, bool firstOnly)
    {
        display_desc_from_file(fileName, prefix, firstOnly, *this);
    }

    // 00439697.
    void display_item_desc(std::uint32_t itemNumber, ItemRecords &items, ItemDescriptionRuntime &runtime)
    {
        auto *item = const_cast<ItemRecord *>(items.get_item_data(itemNumber));
        if (!item)
        {
            return;
        }

        runtime.append(clearLine);
        runtime.setTerminalTextSwitch(runtime.currentUser(), 0x4f);
        runtime.append(whiteText);

        if (item->descriptionAt0CB[0] != '\0' && runtime.sameas(item->descriptionAt0CB, "FILE DESCRIPTION") != 0 &&
            item->descriptionAt108[0] != '\0')
        {
            runtime.displayDescFromFile(item->descriptionAt108, item->descriptionAt145, false);
            runtime.setTerminalTextSwitch(runtime.currentUser(), 0);
            return;
        }

        appendDescriptionField(item->descriptionAt0CB, runtime);
        appendDescriptionField(item->descriptionAt108, runtime);
        appendDescriptionField(item->descriptionAt145, runtime);
        appendDescriptionField(item->descriptionAt182, runtime);
        appendDescriptionField(item->descriptionAt1BF, runtime);
        appendDescriptionField(item->descriptionAt1FC, runtime);
        runtime.append("\r");
        runtime.tell_user(runtime.currentUser());

        if (item->longDescriptionTextAt414 != 0)
        {
            runtime.displayLongText(item->longDescriptionTextAt414, nullptr);
        }
        runtime.setTerminalTextSwitch(runtime.currentUser(), 0);
    }

    // 00437774. The description fields are depadded in place, matching the native
    // record-buffer mutation. File descriptions transmit through the TFS helper.
    void display_LONG_room_desc(RoomRecord *room, RoomDescriptionRuntime &runtime)
    {
        if (!room)
        {
            return;
        }
        const int user = runtime.currentUser();
        runtime.setTerminalTextSwitch(user, 0x4f);
        runtime.append(clearLine);
        runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");

        if (runtime.sameas(room->descriptionsAt13A[0], "FILE DESCRIPTION") != 0 &&
            room->descriptionsAt13A[1][0] != '\0')
        {
            runtime.displayDescFromFile(room->descriptionsAt13A[1], room->descriptionsAt13A[2], false);
            runtime.clrprf();
        }
        else
        {
            runtime.append("    ");
            for (auto &field : room->descriptionsAt13A)
            {
                if (field[0] == '\0')
                {
                    continue;
                }
                runtime.depad(field);
                runtime.appendStringSpace(field);
            }
            runtime.append("\r");
        }

        if (room->roomType != 1)
        {
            return;
        }
        auto *shop = runtime.get_shop_data(room->shopIdAt440);
        if (!shop)
        {
            room->dirty = 1;
            room->roomType = 0;
            room->shopIdAt440 = 0;
            return;
        }

        if (runtime.sameas(shop->descriptionsAt2C[0], "FILE DESCRIPTION") != 0 && shop->descriptionsAt2C[1][0] != '\0')
        {
            runtime.displayDescFromFile(shop->descriptionsAt2C[1], shop->descriptionsAt2C[2], false);
        }
        else
        {
            bool appended = false;
            for (auto &field : shop->descriptionsAt2C)
            {
                if (field[0] == '\0')
                {
                    continue;
                }
                runtime.depad(field);
                runtime.appendStringSpace(field);
                appended = true;
            }
            if (appended)
            {
                runtime.append("\r");
            }
        }
        if (shop->typeAtCC == 7)
        {
            runtime.displayConversionRates(-1);
        }
    }

} // namespace wccmmud
