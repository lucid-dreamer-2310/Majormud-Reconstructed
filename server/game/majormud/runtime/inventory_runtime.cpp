#include "inventory_runtime.hpp"

#include "inventory_display_methods.hpp"
#include "native_content_runtime.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <unordered_map>

namespace wccmmud::runtime
{
    namespace
    {

        class InventoryAdapter final : public wccmmud::InventoryDisplayRuntime,
                                       public RaceRecords,
                                       public ClassRecords,
                                       public SpellRecords
        {
            public:
                InventoryAdapter(const DatStore &data, const StatusCharacterView &character, const CurrencyNames &names)
                    : data_(data), content_(data), currencyNames_(names)
                {
                    if (character.nativeState)
                    {
                        player_ = *character.nativeState;
                        return;
                    }
                    player_.strength = player_.effectiveStrength = character.stats[2];
                    player_.baseMaximumWeight = static_cast<std::uint16_t>(player_.effectiveStrength * 48);
                    if (player_.effectiveStrength > 100)
                    {
                        player_.baseMaximumWeight = static_cast<std::uint16_t>(player_.baseMaximumWeight +
                                                                               player_.effectiveStrength * 36 - 3600);
                    }
                    if (!character.nativeState)
                    {
                        player_.copper = static_cast<std::uint32_t>(character.copper);
                    }
                    player_.weaponHand = static_cast<std::uint32_t>(character.weapon);
                    if (!character.nativeState)
                    {
                        player_.lightItemSlotAt6BA = -1;
                    }

                    const auto count = std::min(character.inventory.size(), std::size(player_.inventoryItems));
                    std::uint32_t carriedWeight = 0;
                    for (std::size_t index = 0; index < count; ++index)
                    {
                        const auto id = static_cast<std::uint32_t>(character.inventory[index]);
                        player_.inventoryItems[index] = id;
                        if (const auto *item = data_.item(static_cast<std::int32_t>(id)))
                        {
                            carriedWeight += static_cast<std::uint16_t>(item->weight);
                        }
                    }
                    player_.carriedItemWeight = static_cast<std::uint16_t>(carriedWeight);
                    for (std::size_t index = 0;
                         index < character.wornItems.size() && index < std::size(player_.wornItems); ++index)
                    {
                        player_.wornItems[index] = static_cast<std::uint32_t>(character.wornItems[index]);
                    }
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

                void setTerminalWidth(int, std::uint8_t) override
                {
                }

                wccmmud::PlayerRecord *get_player(int user) override
                {
                    return user == 0 ? &player_ : nullptr;
                }

                const wccmmud::ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return content_.get_item_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return content_.get_race_data(number);
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return content_.get_class_data(number);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return content_.get_spell_data(number);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user,
                                                    const wccmmud::PlayerRecord *player, std::uint32_t secondary,
                                                    std::int32_t *secondaryValue) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, secondaryValue, *this,
                                                           *this, *this, *this, *this);
                }

                const std::string &output() const
                {
                    return output_;
                }

                const wccmmud::CurrencyNames &currencyNames() const
                {
                    return currencyNames_;
                }

            private:
                const DatStore &data_;
                NativeContent content_;
                wccmmud::PlayerRecord player_{};
                wccmmud::CurrencyNames currencyNames_{};
                std::string output_;
        };

    } // namespace

    std::string renderInventoryRaw(const DatStore &data, const StatusCharacterView &character,
                                   const CurrencyNames &names)
    {
        InventoryAdapter adapter(data, character, names);
        wccmmud::display_inventory_items(0, adapter.currencyNames(), {}, adapter);
        return adapter.output();
    }

} // namespace wccmmud::runtime
