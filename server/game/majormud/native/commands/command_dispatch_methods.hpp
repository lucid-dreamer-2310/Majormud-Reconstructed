#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wccmmud
{

    // Callees selected by handle_commands. The integration adapter can bind these
    // entries to the individual readable command implementations without hiding
    // the original parser-code routing inside the dispatcher itself.
    enum class NativeCommandHandler : std::uint16_t
    {
        move,
        attack,
        look,
        map,
        light,
        use,
        eat,
        drink,
        get,
        drop,
        track,
        tame,
        mesmerize,
        cast,
        give,
        rob,
        list,
        buy,
        sell,
        leave,
        whisper,
        join,
        broadcast,
        suicide,
        follow,
        identity,
        topTen,
        stock,
        smash,
        killblow,
        backstab,
        guard,
        sneak,
        picklock,
        search,
        disarm,
        deposit,
        withdraw,
        borrow,
        repay,
        bankbook,
        open,
        close,
        aid,
        drag,
        sysop,
        bash,
        kick,
        invite,
        uninvite,
        hide,
        punch,
        equip,
        train,
        lock,
        set,
        jumpkick,
        experience,
        create,
        broadgang,
        ask,
        greet,
        disband,
        forgive,
        quit,
        share,
        displayCurrency,
        directMessage,
        gossip,
        appraise,
        auction,
        purge,
        global,
        forget,
        promote,
        demote,
        unstock,
        markup
    };

    class HandleCommandsRuntime : public BufferedGameOutput, public TextPrimitives, public PlayerRecords
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual void rstrin() = 0;

            virtual void useGameMessageBlock() = 0;
            virtual void resetMessageBlock() = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *text) = 0;
            // Expose the host formatter result; handle_commands discards it. STOCK
            // forwards its own child return, as confirmed by 00413d6f.
            virtual std::uint32_t appendWithResult(std::string_view text) = 0;
            virtual std::uint32_t invoke(NativeCommandHandler handler, PlayerRecord *player,
                                         std::int32_t firstArgument = 0, std::int32_t secondArgument = 0) = 0;

            virtual void helpText(const char *topic) = 0;
            virtual void showStatus(int user) = 0;
            virtual void showHealth(int user) = 0;
            virtual void displayInventoryItems(int user) = 0;
            virtual void displayUsersSpells(int user, std::int32_t command) = 0;
            virtual void displayUsersKeys(int user) = 0;
            virtual void displayUserScan(std::uint8_t mode) = 0;
            virtual void displayProfile(int user) = 0;
            virtual bool canSee(int user, PlayerRecord *player, std::int32_t &light,
                                std::string_view &lightDescription) = 0;
            virtual void displayVisibleExits(int user, std::int32_t mode, bool includeHiddenState) = 0;
            virtual void displayParty(int user) = 0;
            virtual void displayListOfActions() = 0;

            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual void tellRoom(std::uint32_t map, std::uint32_t room, int excludedUser, int excludedMonster,
                                  int argument5, std::uint8_t argument6, std::uint8_t argument7,
                                  std::uint8_t visibility) = 0;

            virtual void clearReadiedWeapon(int user) = 0;
            virtual void removeArmour(int user, const char *query, bool secondaryMode) = 0;
            virtual void changeUserRank(int user, std::int32_t rank) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void sendFeedbackMail(int user) = 0;
            virtual bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) = 0;
    };

    std::uint32_t handle_commands(HandleCommandsRuntime &runtime);

} // namespace wccmmud
