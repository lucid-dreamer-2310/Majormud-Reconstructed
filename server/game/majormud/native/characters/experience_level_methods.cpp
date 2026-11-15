#include "experience_level_methods.hpp"

namespace wccmmud
{

    // 00414c39. Experience is split into billions and a remainder; comparing
    // both words is equivalent to the two native unsigned comparisons.
    void lower_level_to_match_experience(PlayerRecord &player, ClassRecords &classes, RaceRecords &races)
    {
        if (player.level == 1)
        {
            return;
        }
        const auto *profession = classes.get_class_data(player.classId);
        const auto *race = races.get_race_data(player.raceId);
        if (!profession || !race)
        {
            return;
        }

        const auto modifier =
            static_cast<int>(profession->experienceModifierAt24) + static_cast<int>(race->experienceModifierAt62);
        do
        {
            const Experience required = new_calc_exp_needed(player.level - 1, modifier);
            const bool belowThreshold =
                player.experienceBillions < required.billions ||
                (player.experienceBillions == required.billions && player.experienceRemainder < required.remainder);
            if (!belowThreshold)
            {
                break;
            }
            player.level = static_cast<std::uint16_t>(player.level - 1);
            player.characterPointsAt6E2 = 0xffffu;
            player.hitPointBonusAt724 = 0;
        } while (player.level > 1);
    }

    // 00414d23. IDA resolves the three arguments to every sub_46c507 call;
    // Ghidra omits them because this unnamed routine has no recovered prototype.
    void normalize_loaded_player_abilities(PlayerRecord *player, ClassRecords &classes, RaceRecords &races,
                                           BufferedGameOutput &output)
    {
        if (!player)
        {
            return;
        }
        int legacy[8]{}; // last seen values for ability IDs 125 through 132
        for (int slot = 0; slot < 30; ++slot)
        {
            const auto id = player->abilityIds[slot];
            if (id >= 125 && id <= 132)
            {
                legacy[id - 125] = player->abilityValues[slot];
            }
            switch (id)
            {
            case 2:
            case 4:
            case 22:
            case 27:
            case 34:
            case 58:
            case 69:
            case 70:
            case 117:
            case 118:
                player->abilityIds[slot] = 0;
                player->abilityValues[slot] = 0;
                break;
            default:
                break;
            }
        }
        const auto add = [&](std::int16_t id, std::int16_t value) { add_player_ability_value(player, id, value); };
        if (legacy[0] == 2)
        {
            add(2, 1);
        }
        if (legacy[1] >= 8 || legacy[2] >= 8 || legacy[3] >= 4)
        {
            switch (player->classId)
            {
            case 1:
            case 2:
            case 3:
            case 15:
                add(4, 1);
                break;
            case 4:
            case 11:
                add(2, 1);
                add(69, 6);
                break;
            case 5:
            case 12:
            case 13:
                add(70, 1);
                add(69, 10);
                break;
            case 6:
            case 9:
            case 10:
                add(117, 6);
                add(118, 6);
                add(27, 1);
                add(69, 4);
                break;
            case 7:
            case 8:
            case 14:
                add(117, 10);
                add(118, 10);
                add(27, 2);
                break;
            default:
                break;
            }
        }
        if (legacy[4] == 2)
        {
            add(70, 1);
        }
        if (legacy[5] == 2)
        {
            add(22, 3);
        }
        if (legacy[6] == 3)
        {
            add(58, 1);
            add(70, 2);
        }
        if (legacy[6] == 2)
        {
            output.tell_user(output.currentUser());
            constexpr std::uint32_t kPenalty = 35000000u;
            const bool directCharge = player->experienceRemainder > kPenalty;
            const bool borrowCharge = !directCharge && player->experienceBillions >= 1;
            const bool charged = directCharge || borrowCharge;
            if (charged)
            {
                output.append(
                    "You have been stripped of 35,000,000 exp, and need to recomplete the red dragon ruby quest.\r");
                output.append(
                    "You will need to exit and re-enter the realm to be retrained so your stats can be verified..");
                // Both original penalty branches reload __imp__usrnum here.
                // The initial tell/prf callbacks may have changed that context.
                output.tell_user(output.currentUser());
                if (directCharge)
                {
                    player->experienceRemainder -= kPenalty;
                }
                else
                {
                    --player->experienceBillions;
                    // TODO: fix — this native borrow constant exceeds a billion.
                    // It can increase total experience despite the penalty message.
                    player->experienceRemainder += 0x3f2f5080u;
                }
                lower_level_to_match_experience(*player, classes, races);
            }
            for (int slot = 0; slot < 30; ++slot)
            {
                if (player->abilityIds[slot] == 131)
                {
                    player->abilityIds[slot] = 0;
                    player->abilityValues[slot] = 0;
                }
            }
        }
        if (legacy[7] == 2)
        {
            add(34, 1);
        }
    }

} // namespace wccmmud
