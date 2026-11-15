#pragma once

#include "economy_methods.hpp"
#include "registration_encoding_methods.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace wccmmud
{

    struct AddonCommandName
    {
            std::int32_t number = 0;
            std::string command;
    };

    struct AddonCommandMap
    {
            std::vector<AddonCommandName> entries;
    };

    void load_addon_command_map(AddonCommandMap &map, const char *path = "WCCADDON.SYS",
                                const std::function<bool(std::size_t)> &allocationGate = {});
    void clear_addon_command_map(AddonCommandMap &map);
    const char *get_addon_command_name(std::int32_t number, AddonCommandMap &map, const char *path = "WCCADDON.SYS");
    bool addon_command_name_matches(const char *query, std::int32_t number, AddonCommandMap &map, TextPrimitives &text,
                                    const char *path = "WCCADDON.SYS");
    std::string_view addon_requirement_name(std::uint32_t addon);

    // Recovered semantic name for FUN_00416e53. Built-in areas return directly;
    // registered add-ons compare a generated turn-number token with WCCADDON.SYS.
    bool addon_is_available(std::uint32_t addon, const char *turnNumber, RegistrationEncodingState &encoding,
                            AddonCommandMap &commands, TextPrimitives &text, const char *path = "WCCADDON.SYS");

    // Semantic form of the version-3 C descriptor registered by an add-on.  In
    // the 32-bit ABI the name begins at +4 and these callbacks occupy +0x24..+0x30.
    struct MudAddonDescriptor
    {
            std::uint32_t interfaceVersion = 3;
            std::string name;
            std::function<void()> appendMenu;
            std::function<bool()> handleCommand;
            std::function<bool(int describedUser)> appendUserDescription;
            std::function<void()> initialize;
    };

    struct MudAddonRegistry
    {
            bool initialized = false;
            std::array<MudAddonDescriptor *, 3> addons{};
            std::size_t count = 0;
    };

    class AddonRegistrationRuntime
    {
        public:
            virtual ~AddonRegistrationRuntime() = default;
            virtual void showStatus(std::string_view title, std::string_view detail) = 0;
    };

    int register_mud_addon(MudAddonDescriptor *addon, MudAddonRegistry &registry, AddonRegistrationRuntime &runtime);

    // Recovered semantic names for FUN_00473faa, FUN_00473fcd,
    // FUN_00473ffe and FUN_00474021.
    void append_addon_menus(MudAddonRegistry &registry);
    bool addon_handles_command(MudAddonRegistry &registry);
    void initialize_mud_addons(MudAddonRegistry &registry);
    void append_addon_user_descriptions(int describedUser, int viewingUser, MudAddonRegistry &registry,
                                        BufferedGameOutput &output);

    class AddonPlayerRuntime : public PlayerRecords, public BufferedGameOutput
    {
        public:
            virtual bool loadPlayer(int user) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void clearPlayer(int user) = 0;
    };

    bool addon_adding_life_to_user(int user, AddonPlayerRuntime &runtime);
    bool addon_adjust_user_wealth(int user, std::uint32_t copper, AddonPlayerRuntime &runtime,
                                  CurrencyRates rates = {});

    class GangShopDepositRuntime : public BufferedGameOutput
    {
        public:
            // Byte +0 of the user's 20-byte entry at 00479100; the deposit messages print only when it is set.
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual void savePlayer(int user) = 0;
            virtual void showStatus(std::string_view title, std::string_view detail) = 0;

            // Verified cache children, reached through defaults so controlled comparisons can record them.
            // The DLL calls get_bankbook_data even without a cache; no cache finds no record here.
            virtual BankbookRecord *getGangLeaderBankbook(BankbookCache *bankbooks, const char *account)
            {
                return bankbooks ? bankbooks->get_bankbook_data(account, 8) : nullptr;
            }

            virtual void saveAllBankbooks(BankbookCache &bankbooks)
            {
                bankbooks.save_all_bankbooks();
            }
    };

    void deposit_gangleaders_account(ShopRecord *shop, std::uint32_t copper, BankbookCache *bankbooks,
                                     GangShopDepositRuntime &runtime);

    class AddonCodesRuntime : public BufferedGameOutput
    {
        public:
            virtual void setCurrentUserSubstate(std::int32_t substate) = 0;
    };

    // Recovered semantic name for FUN_0040505a.
    void display_addon_codes(AddonCodesRuntime &runtime, const char *path = "WCCADDON.SYS");

} // namespace wccmmud
