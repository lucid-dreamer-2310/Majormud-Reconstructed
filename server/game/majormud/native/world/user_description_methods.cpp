#include "user_description_methods.hpp"

#include "player_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto kCyanHeading = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                      "\x1b[[\x1b[1;36m| \b \b \b \b]";
        constexpr auto kWhiteText = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr auto kRedText = "\x1b[[\x1b[31m| \b \b \b]";
        constexpr auto kYellowText = "\x1b[[\x1b[33m| \b \b \b]";
        constexpr auto kGreenText = "\x1b[[\x1b[32m| \b \b \b]";
        constexpr auto kCyanText = "\x1b[[\x1b[36m| \b \b \b]";

        template <typename... Args> std::string formatNative(std::string_view format, Args... args)
        {
            const std::string owned(format);
            const int length = std::snprintf(nullptr, 0, owned.c_str(), args...);
            if (length <= 0)
            {
                return {};
            }
            std::string result(static_cast<std::size_t>(length), '\0');
            std::snprintf(result.data(), result.size() + 1, owned.c_str(), args...);
            return result;
        }

        std::string boundedText(const char *text, std::size_t capacity)
        {
            std::size_t length = 0;
            while (length < capacity && text[length] != '\0')
            {
                ++length;
            }
            return std::string(text, length);
        }

        std::size_t baseTier(std::uint16_t value)
        {
            if (value < 30)
            {
                return 0;
            }
            if (value < 40)
            {
                return 1;
            }
            if (value < 50)
            {
                return 2;
            }
            if (value < 60)
            {
                return 3;
            }
            if (value < 70)
            {
                return 4;
            }
            if (value < 80)
            {
                return 5;
            }
            if (value < 90)
            {
                return 6;
            }
            if (value < 100)
            {
                return 7;
            }
            return 8;
        }

        std::string strengthDescription(std::uint16_t value)
        {
            static constexpr std::array<const char *, 10> text{"puny",
                                                               "weak",
                                                               "slightly built",
                                                               "moderately built",
                                                               "well built",
                                                               "muscular",
                                                               "powerfully built",
                                                               "heroically proportioned",
                                                               "Herculean",
                                                               "physically Godlike"};
            const auto tier = baseTier(value);
            if (tier < 8)
            {
                return text[tier];
            }
            return value < 110 ? text[8] : text[9];
        }

        std::string agilityDescription(std::uint16_t value)
        {
            static constexpr std::array<const char *, 9> text{
                "slowly",         "clumsily",     "slugishly",          "cautiously",
                "gracefully",     "very swiftly", "with uncanny speed", "with catlike agility",
                "blindingly fast"};
            return text[baseTier(value)];
        }

        std::string healthDescription(std::uint16_t value)
        {
            static constexpr std::array<const char *, 9> text{"sickly", "frail",   "thin",     "healthy", "stout",
                                                              "solid",  "massive", "gigantic", "colossal"};
            return text[baseTier(value)];
        }

        std::string intellectDescription(std::uint16_t value)
        {
            static constexpr std::array<const char *, 9> text{"utterly moronic", "quite stupid", "slightly dull",
                                                              "intelligent",     "bright",       "extremely clever",
                                                              "brilliant",       "a genius",     "all-knowing"};
            return text[baseTier(value)];
        }

        std::string charmDescription(const PlayerRecord &player, int describedUser, PlayerRecords &players)
        {
            switch (baseTier(player.effectiveCharm))
            {
            case 0:
                return "openly hostile and quite revolting";
            case 1:
                return "hostile and rather unappealing";
            case 2:
                return "quite unfriendly and aloof";
            case 3:
                return "likable in an unassuming sort of way";
            case 4:
                return "quite attractive and pleasant to be around";
            case 5:
                return formatNative("charismatic and outgoing.  You can't help but like %s",
                                    object_pronoun(describedUser, players));
            case 6:
                return "extremely likeable, and fairly radiates charisma";
            case 7:
                return formatNative("incredibly charismatic.  You are almost overpowered by %s "
                                    "strong personality",
                                    possessive_pronoun(describedUser, players));
            default:
                return formatNative("overwhelmingly charismatic.  You almost drop to your knees in "
                                    "wonder at the sight of %s!",
                                    object_pronoun(describedUser, players));
            }
        }

        std::string willpowerDescription(const PlayerRecord &player, int describedUser, PlayerRecords &players)
        {
            switch (baseTier(player.effectiveWillpower))
            {
            case 0:
                return "seems selfish and hot-tempered";
            case 1:
                return "seems sullen and impulsive";
            case 2:
                return "seems a little naive";
            case 3:
                return "looks fairly knowledgeable";
            case 4:
                return "looks quite experienced and wise";
            case 5:
                return formatNative("has a worldly air about %s", object_pronoun(describedUser, players));
            case 6:
                return formatNative("seems to possess a wisdom beyond %s years",
                                    possessive_pronoun(describedUser, players));
            case 7:
                return "seems to be in an enlightened state of mind";
            default:
                return formatNative("looks like %s is one with the Gods", subject_pronoun(describedUser, players));
            }
        }

        std::string hairColor(std::uint8_t value)
        {
            static constexpr std::array<const char *, 10> values{"black",      "white",  "silver", "red",  "brown",
                                                                 "dark brown", "blonde", "green",  "blue", "grey"};
            return value < values.size() ? values[value] : values[0];
        }

        std::string hairLength(std::uint8_t value)
        {
            static constexpr std::array<const char *, 6> values{"no",    "short ",        "shoulder-length ",
                                                                "long ", "waist-length ", "ankle-length "};
            return value < values.size() ? values[value] : values[0];
        }

        std::string eyeColor(std::uint8_t value)
        {
            static constexpr std::array<const char *, 17> values{
                "black",      "crimson",    "yellow",       "pale blue",    "sea-blue",   "dark blue",
                "grey-blue",  "slate grey", "bright green", "forest-green", "pale green", "chesnut-brown",
                "dark brown", "hazel",      "violet",       "lavender",     "golden"};
            return value < values.size() ? values[value] : values[0];
        }

        std::string woundDescription(const PlayerRecord &player)
        {
            const auto percent = (static_cast<std::int32_t>(player.healthAtB0) * 100) /
                                 static_cast<std::int16_t>(player.maximumHitPoints);
            if (player.healthAtB0 < 1)
            {
                return "mortally wounded";
            }
            if (percent < 20)
            {
                return "critically wounded";
            }
            if (percent < 40)
            {
                return "severely wounded";
            }
            if (percent < 60)
            {
                return "heavily wounded";
            }
            if (percent < 80)
            {
                return "moderately wounded";
            }
            if (percent < 100)
            {
                return "slightly wounded";
            }
            return "unwounded";
        }

        const char *equipmentLocation(std::uint8_t value)
        {
            static constexpr std::array<const char *, 20> locations{
                "Nowhere", "Worn",  "Head",     "Hands",  "Finger", "Feet", "Arms", "Back",  "Neck", "Legs",
                "Waist",   "Torso", "Off-Hand", "Finger", "Wrist",  "Ears", "Worn", "Wrist", "Eyes", "Face"};
            // TODO: fix (native behavior) — the DLL uses this byte as an unchecked
            // pointer-table index. Valid WCCITEM2 records use only 0..19.
            return locations[value];
        }

        void appendHeader(const PlayerRecord &player, UserDescriptionRuntime &runtime)
        {
            const auto first = boundedText(player.characterName.first, sizeof player.characterName.first);
            const auto last = boundedText(player.characterName.last, sizeof player.characterName.last);
            // prf("%s%s %s%s", "[ ", first, last, last[0] ? " ]" : "]") and prf(" (%s)", gang): one prf each.
            runtime.append(kCyanHeading);
            runtime.append(formatNative("%s%s %s%s", "[ ", first.c_str(), last.c_str(), last.empty() ? "]" : " ]"));
            if (player.editedAt6FC != 0)
            {
                runtime.append(kRedText);
                runtime.append(" -- Immortal !");
            }
            runtime.append(kWhiteText);
            if (player.gangNameAt6C8[0] != '\0')
            {
                runtime.append(
                    formatNative(" (%s)", boundedText(player.gangNameAt6C8, sizeof player.gangNameAt6C8).c_str()));
            }
        }

    } // namespace

    // 00437a49. Render LOOK's player description, active visual spell messages,
    // add-on text, and equipped/readied inventory for the current viewing user.
    void display_user_desc(int describedUser, MessageCache &messages, TextBlockTable &textBlocks,
                           MudAddonRegistry &addons, UserDescriptionRuntime &runtime)
    {
        auto *player = runtime.get_player(describedUser);
        if (!player)
        {
            return;
        }
        // Stock 00437E4A executes signed IDIV before any header or ability gate.
        const auto wound = woundDescription(*player);
        const auto bleeding =
            player->healthAtB0 < 1 && player->aidRecoveryAt6A8 == 0 ? " and is bleeding heavily!" : "";
        // The DLL builds these stat phrases before the header and ability gates.
        // Their pronoun calls each perform a fresh lookup of describedUser.
        const auto charm = charmDescription(*player, describedUser, runtime);
        const auto willpower = willpowerDescription(*player, describedUser, runtime);
        const int viewingUser = runtime.currentUser();
        appendHeader(*player, runtime);

        if (user_has_ability(9, -1, player, runtime, runtime, runtime, runtime, runtime))
        {
            runtime.append("\rA shadowy figure\r");
            runtime.tell_user(viewingUser);
            return;
        }

        const auto customDescription = runtime.get_user_ability_value(0xb2, -1, player, 0xffffffffu, nullptr);
        if (customDescription != 0)
        {
            runtime.append("\r");
            runtime.displayLongText(static_cast<std::uint32_t>(customDescription), textBlocks);
            return;
        }

        runtime.setTerminalTextSwitch(viewingUser, 0x4f);
        auto hair = hairLength(player->hairLengthAt6DC);
        auto hairColour = hairColor(player->hairColorAt6DD);
        if (player->hairLengthAt6DC == 0 || player->hairLengthAt6DC > 5)
        {
            hairColour.clear();
        }
        const auto firstName = boundedText(player->characterName.first, sizeof player->characterName.first);

        runtime.append(formatNative("\r%s is a %s, %s ", firstName.c_str(),
                                    healthDescription(player->effectiveHealth).c_str(),
                                    strengthDescription(player->effectiveStrength).c_str()));
        // The arguments are pushed right to left: the class name is looked up before the race name.
        const auto profession = runtime.className(player->classId);
        const auto race = runtime.raceName(player->raceId);
        runtime.append(formatNative("%s %s with ", race.c_str(), profession.c_str()));
        runtime.append(formatNative("%s%s hair and %s eyes.  ", hair.c_str(), hairColour.c_str(),
                                    eyeColor(player->eyeColorAt6DF).c_str()));
        runtime.append(formatNative("%s moves %s, and is %s.  ", subject_pronoun_capitalized(describedUser, runtime),
                                    agilityDescription(player->effectiveAgility).c_str(), charm.c_str()));
        runtime.append(formatNative("%s appears to be %s and %s.  ", firstName.c_str(),
                                    intellectDescription(player->effectiveIntellect).c_str(), willpower.c_str()));
        runtime.append(formatNative("%s is %s%s.\r", subject_pronoun_capitalized(describedUser, runtime), wound.c_str(),
                                    bleeding));
        runtime.tell_user(viewingUser);

        for (std::size_t slot = 0; slot < 10; ++slot)
        {
            const auto spellNumber = player->activeSpells[slot];
            if (spellNumber == 0)
            {
                continue;
            }
            const auto *spell = runtime.get_spell_data(spellNumber);
            if (!spell)
            {
                continue;
            }
            const auto messageNumber = static_cast<std::uint32_t>(get_spell_ability_value(0x73, 0, spell, runtime));
            if (messageNumber == 0)
            {
                continue;
            }
            const auto *message = messages.get_message_data(messageNumber);
            if (!message || message->line2[0] == '\0')
            {
                continue;
            }
            runtime.append(formatNative(message_line(*message, 2), object_pronoun(describedUser, runtime)));
            runtime.append("\r");
            runtime.tell_user(viewingUser);
        }

        append_addon_user_descriptions(describedUser, viewingUser, addons, runtime);
        runtime.setTerminalTextSwitch(viewingUser, 0);
        runtime.append(kYellowText);
        runtime.append(formatNative("\r%s is equipped with:\r\r", subject_pronoun_capitalized(describedUser, runtime)));
        runtime.append(kGreenText);

        std::array<std::uint8_t, 20> displayedWorn{};
        int displayedCount = 0;
        for (std::size_t inventorySlot = 0; inventorySlot < 100; ++inventorySlot)
        {
            const auto itemNumber = player->inventoryItems[inventorySlot];
            if (itemNumber == 0)
            {
                continue;
            }

            if (static_cast<int>(inventorySlot) == player->lightItemSlotAt6BA)
            {
                const auto *item = runtime.get_item_data(itemNumber);
                // Stock loc_438E92 reads type +0x2F4 without a null check.
                if (item->typeAt2F4 == 6)
                {
                    ++displayedCount;
                    runtime.append(kGreenText);
                    runtime.append(formatNative("%-30.30s %s(Readied)\r", item->name, kCyanText));
                }
            }

            for (std::size_t wornSlot = 0; wornSlot < 20; ++wornSlot)
            {
                if (displayedWorn[wornSlot] != 0 ||
                    player->wornItems[wornSlot] != player->inventoryItems[inventorySlot])
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(player->inventoryItems[inventorySlot]);
                if (!item)
                {
                    runtime.internalError(
                        formatNative("display_user_desc: Item not found: %d",
                                     static_cast<std::int32_t>(player->inventoryItems[inventorySlot])),
                        describedUser);
                    player->wornItems[wornSlot] = 0;
                    player->inventoryItems[inventorySlot] = 0;
                    continue;
                }

                displayedWorn[wornSlot] = 1;
                ++displayedCount;
                runtime.append(kGreenText);
                const auto location = equipmentLocation(item->equipRequirementAt398);
                const auto uses = player->inventoryUses[inventorySlot];
                if (uses != -1 && runtime.diagnosticMode(viewingUser) != 0)
                {
                    runtime.append(
                        formatNative("%s (%d) %s(%s)\r", item->name, static_cast<int>(uses), kCyanText, location));
                }
                else
                {
                    runtime.append(formatNative("%-30.30s %s(%s)\r", item->name, kCyanText, location));
                }
            }
        }

        if (player->weaponHand != 0)
        {
            if (const auto *item = runtime.get_item_data(player->weaponHand))
            {
                ++displayedCount;
                runtime.append(kGreenText);
                runtime.append(formatNative("%-30.30s %s(Weapon Hand)\r", item->name, kCyanText));
            }
        }
        if (displayedCount == 0)
        {
            runtime.append("Nothing\r");
        }
        runtime.append("\r");
        runtime.tell_user(viewingUser);
    }

    void UserDescriptionRuntime::displayLongText(std::uint32_t blockNumber, TextBlockTable &textBlocks)
    {
        (void)display_LONG_text(blockNumber, nullptr, textBlocks, *this);
    }

} // namespace wccmmud
