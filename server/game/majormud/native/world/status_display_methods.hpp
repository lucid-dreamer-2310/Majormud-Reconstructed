#pragma once

#include "equipment_methods.hpp"
#include "record_caches.hpp"
#include "support_methods.hpp"

namespace wccmmud
{

    class StatusDisplayRuntime : public BufferedGameOutput,
                                 public PlayerRecords,
                                 public SpellRecords,
                                 public RaceRecords,
                                 public ClassRecords,
                                 public ItemRecords,
                                 public UserAbilities
    {
        public:
            // Per-terminal runtime byte +0: nonzero enables value/round spell details.
            virtual bool detailedSpellStatus(int user) const = 0;

            // Verified children reached through this runtime by default; the original-DLL runner records them.
            virtual void restructureExperience(PlayerRecord &player)
            {
                restructure_experience(&player);
            }

            virtual const char *raceName(std::uint32_t race, RecordDatabase &database)
            {
                return get_race_name(race, database);
            }

            virtual const char *className(std::uint32_t profession, RecordDatabase &database)
            {
                return get_class_name(profession, database);
            }

            virtual std::int32_t armourRating(PlayerRecord &player, std::int32_t &damageResistance)
            {
                return get_armour_rating(&player, damageResistance, *this, *this);
            }

            virtual bool userHasAbility(std::uint32_t ability, const PlayerRecord &player)
            {
                return user_has_ability(ability, -1, &player, *this, *this, *this, *this, *this);
            }

            virtual std::int32_t spellAbilityValue(std::uint32_t ability, const SpellRecord &spell)
            {
                return get_spell_ability_value(ability, 0, &spell, *this);
            }

            virtual MessageRecord *messageData(std::uint32_t number, MessageCache &messages)
            {
                return messages.get_message_data(number);
            }
    };

    void show_status(int playerUser, MessageCache &messages, RecordDatabase &database, StatusDisplayRuntime &runtime);

} // namespace wccmmud
