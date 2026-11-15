#include "room_item_runtime.hpp"
#include "host_text.hpp"

#include "room_item_display_methods.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

namespace wccmmud::runtime
{
    namespace
    {

        [[noreturn]] void unsupportedCallback()
        {
            throw std::logic_error("visible room item display used an unavailable host callback");
        }

        class RoomItemAdapter final : public wccmmud::PlayerRecords,
                                      public wccmmud::ItemRecords,
                                      public wccmmud::RoomRecords,
                                      public wccmmud::GameSessions,
                                      public wccmmud::RandomSource,
                                      public wccmmud::RoomItemDisplayFormatting,
                                      public wccmmud::ItemDescriptionRuntime
        {
            public:
                RoomItemAdapter(const DatStore &data, const RoomDefinition &room, const CurrencyNames &names)
                    : data_(data), names_(names)
                {
                    room_.mapNumber = static_cast<std::uint32_t>(room.map);
                    room_.roomNumber = static_cast<std::uint32_t>(room.number);
                    player_.mapNumber = room_.mapNumber;
                    player_.roomNumber = room_.roomNumber;
                    for (std::size_t index = 0; index < room.visibleItemIds.size(); ++index)
                    {
                        room_.visibleItemIdsAt470[index] = room.visibleItemIds[index];
                        room_.visibleItemDuplicatesAt574[index] = room.visibleItemDuplicates[index];
                    }
                    room_.runicAt534 = room.visibleCurrencies[0];
                    room_.platinumAt538 = room.visibleCurrencies[1];
                    room_.goldAt53C = room.visibleCurrencies[2];
                    room_.silverAt540 = room.visibleCurrencies[3];
                    room_.copperAt544 = room.visibleCurrencies[4];
                }

                RoomItemAdapter(const DatStore &data, const RoomRecord &room, const PlayerRecord &player,
                                RandomSource &random, const CurrencyNames &names)
                    : random_(&random), data_(data), player_(player), room_(room), names_(names)
                {
                }

                PlayerRecord &player()
                {
                    return player_;
                }

                wccmmud::RoomRecord &room()
                {
                    return room_;
                }

                wccmmud::RoomItemDisplayScratch &scratch()
                {
                    return scratch_;
                }

                const wccmmud::CurrencyNames &currencyNames() const
                {
                    return names_;
                }

                std::string_view runicName() const
                {
                    return names_.plural[4];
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

                wccmmud::PlayerRecord *get_player(int user) override
                {
                    return user == 0 ? &player_ : nullptr;
                }

                const wccmmud::ItemRecord *get_item_data(std::uint32_t number) override
                {
                    const auto found = items_.find(number);
                    if (found != items_.end())
                    {
                        return &found->second;
                    }
                    const auto *source = data_.item(static_cast<std::int32_t>(number));
                    if (!source)
                    {
                        return nullptr;
                    }
                    wccmmud::ItemRecord item{};
                    if (!data_.copyRecord(number, item))
                    {
                        return nullptr;
                    }
                    item.number = number;
                    const auto count = std::min(source->name.size(), sizeof(item.name) - 1);
                    std::memcpy(item.name, source->name.data(), count);
                    return &items_.emplace(number, item).first->second;
                }

                wccmmud::RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return room == room_.roomNumber && map == room_.mapNumber ? &room_ : nullptr;
                }

                int terminalCount() const override
                {
                    return 1;
                }

                wccmmud::HostUserView usroff(int) override
                {
                    return {};
                }

                std::int32_t gameModule() const override
                {
                    return 0;
                }

                std::uint8_t runtimeState(int) const override
                {
                    return 0;
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t last) override
                {
                    if (random_)
                    {
                        return random_->genrdn(first, last);
                    }
                    unsupportedCallback();
                }

                std::string_view sprUnsignedLong(std::uint32_t amount) override
                {
                    formatted_ = std::to_string(amount);
                    return formatted_;
                }

                void prfCurrencyLine(std::string_view amount, std::string_view name) override
                {
                    append(amount);
                    append(" ");
                    append(name);
                }

                void setTerminalTextSwitch(int, int) override
                {
                }

                void depad(char *field) override
                {
                    depadText(field);
                }

                void displayLongText(std::uint32_t, const char *) override
                {
                    unsupportedCallback();
                }

                void configurePagination(int, int, int, int, std::string_view) override
                {
                    unsupportedCallback();
                }

                bool openTextFile(const char *) override
                {
                    unsupportedCallback();
                }

                bool readTextLine() override
                {
                    unsupportedCallback();
                }

                int textFileState() const override
                {
                    unsupportedCallback();
                }

                std::string_view textLine() const override
                {
                    unsupportedCallback();
                }

                bool matchTextPrefix(const char *, std::string_view &) override
                {
                    unsupportedCallback();
                }

                void abortTextFile() override
                {
                    unsupportedCallback();
                }

                void internalError(std::string_view, int) override
                {
                    unsupportedCallback();
                }

                std::int16_t sameto(const char *, const char *) override
                {
                    unsupportedCallback();
                }

                std::int16_t sameas(const char *, const char *) override
                {
                    unsupportedCallback();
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
                RandomSource *random_ = nullptr;
                const DatStore &data_;
                wccmmud::PlayerRecord player_{};
                wccmmud::RoomRecord room_{};
                wccmmud::RoomItemDisplayScratch scratch_{};
                wccmmud::CurrencyNames names_{};
                std::unordered_map<std::uint32_t, wccmmud::ItemRecord> items_;
                std::string formatted_;
                std::string output_;
        };

    } // namespace

    std::string renderRoomItemsRaw(const DatStore &data, RoomRecord &room, PlayerRecord &player, RandomSource &random,
                                   bool hidden, const CurrencyNames &names)
    {
        RoomItemAdapter adapter(data, room, player, random, names);
        RoomItemDisplayContext context{
            adapter,           adapter, adapter, adapter, adapter, adapter.currencyNames(), adapter.runicName(),
            adapter.scratch(), adapter, adapter, adapter};
        display_items_in_room(0, &adapter.room(), 1, hidden ? 1 : 0, context);
        room = adapter.room();
        player = adapter.player();
        return adapter.output();
    }

    std::string renderVisibleRoomItemsRaw(const DatStore &data, const RoomDefinition &room, const CurrencyNames &names)
    {
        RoomItemAdapter adapter(data, room, names);
        wccmmud::RoomItemDisplayContext context{
            adapter,           adapter, adapter, adapter, adapter, adapter.currencyNames(), adapter.runicName(),
            adapter.scratch(), adapter, adapter, adapter};
        wccmmud::display_items_in_room(0, &adapter.room(), 1, 0, context);
        return adapter.output();
    }

} // namespace wccmmud::runtime
