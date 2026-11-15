#include "share_currency_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        std::uint32_t *currency_balance(PlayerRecord &player, std::int32_t currency)
        {
            switch (currency)
            {
            case 0:
                return &player.copper;
            case 1:
                return &player.silver;
            case 2:
                return &player.gold;
            case 3:
                return &player.platinum;
            case 4:
                return &player.runic;
            default:
                return nullptr;
            }
        }

        constexpr auto outputPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";

    } // namespace

    // 0046d254. The giver is included in the divisor and keeps the remainder.
    // Eligibility is evaluated again during distribution, as in the DLL. An
    // unknown currency reports the internal error at each of the three balance
    // updates and otherwise runs the whole command, as the original does.
    std::uint32_t share_currency(int user, std::uint32_t amount, std::int32_t currency, bool withRoom,
                                 const CurrencyNames &names, ShareCurrencyRuntime &runtime)
    {
        auto *giver = runtime.get_player(user);
        if (!giver)
        {
            return 0;
        }
        auto *giverBalance = currency_balance(*giver, currency);
        if (giverBalance)
        {
            if (amount > *giverBalance)
            {
                amount = *giverBalance;
            }
            *giverBalance -= amount;
        }
        else
        {
            runtime.internalError(user, "share_currency");
        }
        if (amount == 0)
        {
            runtime.append(outputPrefix);
            runtime.append("You do not have enough to share!\r");
            runtime.tell_user(user);
            return 1;
        }

        const auto eligiblePartyMember = [&](std::int16_t &memberUser) -> PlayerRecord *
        {
            if (memberUser == -1 || memberUser == user)
            {
                return nullptr;
            }
            auto *recipient = runtime.get_player(memberUser);
            if (!recipient || !runtime.activeGameUser(memberUser))
            {
                memberUser = -1;
                return nullptr;
            }
            const bool linked = (recipient->followingUserAt6AA == giver->followingUserAt6AA ||
                                 recipient->followingUserAt6AA == user || giver->followingUserAt6AA == memberUser) &&
                                (giver->followingUserAt6AA != -1 || recipient->followingUserAt6AA != -1);
            const bool reachable = recipient->movementBlockAt5F6 == 0 || (giver->flagsAt6F4 & 0x2000u) != 0;
            return linked && reachable && (recipient->flagsAt700 & 0x0008u) == 0 ? recipient : nullptr;
        };
        const auto eligibleRoomUser = [&](int otherUser) -> PlayerRecord *
        {
            if (otherUser == user || !runtime.activeGameUser(otherUser))
            {
                return nullptr;
            }
            auto *recipient = runtime.get_player(otherUser);
            if (!recipient || recipient->roomNumber != giver->roomNumber || recipient->mapNumber != giver->mapNumber)
            {
                return nullptr;
            }
            if (recipient->movementBlockAt5F6 != 0 && (giver->flagsAt6F4 & 0x2000u) == 0)
            {
                return nullptr;
            }
            return (recipient->flagsAt700 & 0x0008u) == 0 ? recipient : nullptr;
        };

        std::int32_t participants = 1;
        if (withRoom)
        {
            for (int other = 0; other < runtime.terminalCount(); ++other)
            {
                if (eligibleRoomUser(other))
                {
                    ++participants;
                }
            }
        }
        else
        {
            for (auto &member : giver->groupMembersAt6AE)
            {
                if (eligiblePartyMember(member))
                {
                    ++participants;
                }
            }
        }

        const auto perPerson = static_cast<std::int32_t>(amount) / participants;
        const auto remainder = amount - static_cast<std::uint32_t>(perPerson * participants);
        if (giverBalance)
        {
            *giverBalance += remainder + static_cast<std::uint32_t>(perPerson);
        }
        else
        {
            runtime.internalError(user, "share_currency");
        }

        const std::string giverName = giver->name;
        const auto map = giver->mapNumber;
        const auto room = giver->roomNumber;
        const auto amountText = std::to_string(perPerson);
        // The name is only read for a recipient; an unknown currency has none.
        const std::string currencyName(giverBalance
                                           ? proper_currency_name(perPerson, static_cast<std::size_t>(currency), names)
                                           : std::string_view());
        const auto giveTo = [&](int otherUser, PlayerRecord &recipient)
        {
            if (auto *recipientBalance = currency_balance(recipient, currency))
            {
                *recipientBalance += static_cast<std::uint32_t>(perPerson);
            }
            else
            {
                runtime.internalError(user, "share_currency");
            }
            const std::string recipientName = recipient.name;
            runtime.append(outputPrefix);
            runtime.append("You gave " + recipientName + " " + amountText + " " + currencyName + "\r");
            runtime.tell_user(user);
            runtime.append(outputPrefix);
            runtime.append(giverName + " gave you " + amountText + " " + currencyName + "\r");
            runtime.prfPrompt(otherUser);
            runtime.tell_user(otherUser);
            runtime.append(outputPrefix);
            runtime.append(giverName + " just gave " + recipientName + " some coins.\r");
            runtime.tell_room(map, room, user, otherUser, 0, 1, 1, 0xff);
            runtime.savePlayer(otherUser);
        };
        if (withRoom)
        {
            for (int other = 0; other < runtime.terminalCount(); ++other)
            {
                if (auto *recipient = eligibleRoomUser(other))
                {
                    giveTo(other, *recipient);
                }
            }
        }
        else
        {
            for (auto &member : giver->groupMembersAt6AE)
            {
                if (auto *recipient = eligiblePartyMember(member))
                {
                    giveTo(member, *recipient);
                }
            }
        }

        // The DLL's "nobody to share with" branch is unreachable: the giver
        // initializes participants to one and it is never decremented.
        runtime.savePlayer(user);
        return 1;
    }

} // namespace wccmmud
