#include "shop_runtime.hpp"

#include "economy_methods.hpp"
#include "equipment_methods.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <stdexcept>
#include <unordered_map>

namespace wccmmud::runtime
{
    namespace
    {

        template <std::size_t Size> void copyText(char (&target)[Size], const std::string &source)
        {
            std::memcpy(target, source.data(), std::min(source.size(), Size - 1));
        }

        class ShopAdapter final : public wccmmud::ShopRecords,
                                  public wccmmud::PlayerRecords,
                                  public wccmmud::ItemRecords,
                                  public wccmmud::SpellRecords,
                                  public wccmmud::RaceRecords,
                                  public wccmmud::ClassRecords,
                                  public wccmmud::ShopDisplayRuntime
        {
            public:
                ShopAdapter(const DatStore &data, const ShopDefinition &shop, const StatusCharacterView &character,
                            const std::unordered_map<std::int32_t, std::uint16_t> &purchases,
                            const CurrencyNames &names)
                    : data_(data), names_(names)
                {
                    shop_.number = static_cast<std::uint32_t>(shop.number);
                    copyText(shop_.name, shop.name);
                    shop_.typeAtCC = shop.type;
                    shop_.markupPercentAtD2 = shop.markupPercent;
                    for (std::size_t index = 0; index < shop.itemNumbers.size(); ++index)
                    {
                        const auto id = shop.itemNumbers[index];
                        shop_.itemIds[index] = static_cast<std::uint32_t>(id);
                        shop_.maximumStock[index] = shop.maximumStock[index];
                        shop_.restockIntervalMinutes[index] = shop.restockMinutes[index];
                        shop_.restockAmounts[index] = shop.restockAmounts[index];
                        const auto bought = purchases.find(id);
                        const auto count = bought == purchases.end() ? 0 : bought->second;
                        shop_.currentStock[index] = shop.currentStock[index] > count
                                                        ? static_cast<std::uint16_t>(shop.currentStock[index] - count)
                                                        : 0;
                    }
                    player_.raceId = static_cast<std::uint16_t>(character.race);
                    player_.classId = static_cast<std::uint16_t>(character.characterClass);
                    player_.level = character.level;
                    player_.charm = player_.effectiveCharm = character.stats[5];
                    player_.weaponHand = static_cast<std::uint32_t>(character.weapon);
                    for (std::size_t index = 0;
                         index < character.inventory.size() && index < std::size(player_.inventoryItems); ++index)
                    {
                        player_.inventoryItems[index] = static_cast<std::uint32_t>(character.inventory[index]);
                    }
                    for (std::size_t index = 0;
                         index < character.wornItems.size() && index < std::size(player_.wornItems); ++index)
                    {
                        player_.wornItems[index] = static_cast<std::uint32_t>(character.wornItems[index]);
                    }
                    if (const auto *source = data_.race(character.race))
                    {
                        race_.number = static_cast<std::uint16_t>(source->number);
                        std::copy(source->abilityIds.begin(), source->abilityIds.end(), race_.abilityIds);
                        std::copy(source->abilityValues.begin(), source->abilityValues.end(), race_.abilityValues);
                    }
                    if (const auto *source = data_.characterClass(character.characterClass))
                    {
                        profession_.number = static_cast<std::uint16_t>(source->number);
                        profession_.magicType = source->magicType;
                        profession_.magicLevel = source->magicLevel;
                        profession_.weaponCategory = source->weaponCategory;
                        profession_.armourCategory = source->armourCategory;
                        std::copy(source->abilityIds.begin(), source->abilityIds.end(), profession_.abilityIds);
                        std::copy(source->abilityValues.begin(), source->abilityValues.end(),
                                  profession_.abilityValues);
                    }
                }

                int currentUser() const override
                {
                    return 0;
                }

                void append(std::string_view text) override
                {
                    pending_.append(text);
                }

                void tell_user(int) override
                {
                    output_ += pending_;
                    pending_.clear();
                }

                void clrprf() override
                {
                    pending_.clear();
                }

                wccmmud::ShopRecord *get_shop_data(std::uint32_t number) override
                {
                    return number == shop_.number ? &shop_ : nullptr;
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
                    item.number = number;
                    copyText(item.name, source->name);
                    item.baseCostAt322 = source->baseCost;
                    item.currencyIndexAt429 = source->currencyIndex;
                    item.typeAt2F4 = static_cast<std::uint16_t>(source->type);
                    item.weaponType = source->weaponType;
                    item.armourType = source->armourType;
                    item.equipRequirementAt398 = source->equipRequirement;
                    std::copy(source->allowedClasses.begin(), source->allowedClasses.end(), item.allowedClasses);
                    std::copy(source->allowedRaces.begin(), source->allowedRaces.end(), item.allowedRaces);
                    std::copy(source->abilityIds.begin(), source->abilityIds.end(), item.abilityIds);
                    std::copy(source->abilityValues.begin(), source->abilityValues.end(), item.abilityValues);
                    return &items_.emplace(number, item).first->second;
                }

                const wccmmud::SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    const auto found = spells_.find(number);
                    if (found != spells_.end())
                    {
                        return &found->second;
                    }
                    if (number > 0xffffu)
                    {
                        return nullptr;
                    }
                    const auto *source = data_.spell(static_cast<std::uint16_t>(number));
                    if (!source)
                    {
                        return nullptr;
                    }
                    wccmmud::SpellRecord spell{};
                    spell.number = source->number;
                    copyText(spell.name, source->name);
                    spell.requiredLevel = source->requiredLevel;
                    spell.requiredMagicType = source->requiredMagicType;
                    spell.requiredMagicLevel = source->requiredMagicLevel;
                    std::copy(source->abilityIds.begin(), source->abilityIds.end(), spell.abilityIds);
                    std::copy(source->abilityValues.begin(), source->abilityValues.end(), spell.abilityValues);
                    return &spells_.emplace(number, spell).first->second;
                }

                const wccmmud::RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return number == race_.number ? &race_ : nullptr;
                }

                const wccmmud::ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return number == profession_.number ? &profession_ : nullptr;
                }

                bool diagnosticsEnabled(int) const override
                {
                    return false;
                }

                bool userCanUse(const wccmmud::PlayerRecord &player, const wccmmud::ItemRecord &item) override
                {
                    return wccmmud::user_can_use(&player, &item, *this, *this, *this, *this, *this, equipmentState_,
                                                 *this);
                }

                bool spellTooPowerful() const override
                {
                    return equipmentState_.spellTooPowerful != 0;
                }

                void internalError(std::string_view, int) override
                {
                    throw std::logic_error("native shop listing requested missing records");
                }

                const wccmmud::CurrencyNames &currencyNames() const
                {
                    return names_;
                }

                const std::string &output() const
                {
                    return output_;
                }

            private:
                const DatStore &data_;
                wccmmud::ShopRecord shop_{};
                wccmmud::PlayerRecord player_{};
                wccmmud::RaceRecord race_{};
                wccmmud::ClassRecord profession_{};
                wccmmud::EquipmentUseState equipmentState_{};
                wccmmud::CurrencyNames names_{};
                std::unordered_map<std::uint32_t, wccmmud::ItemRecord> items_;
                std::unordered_map<std::uint32_t, wccmmud::SpellRecord> spells_;
                std::string pending_;
                std::string output_;
        };

    } // namespace

    std::string renderShopListRaw(const DatStore &data, const ShopDefinition &shop,
                                  const StatusCharacterView &character,
                                  const std::unordered_map<std::int32_t, std::uint16_t> &purchases,
                                  const CurrencyNames &names)
    {
        ShopAdapter adapter(data, shop, character, purchases, names);
        wccmmud::display_shop_items(static_cast<std::uint32_t>(shop.number), 0, adapter, adapter, adapter,
                                    adapter.currencyNames(), adapter);
        return adapter.output();
    }

} // namespace wccmmud::runtime
