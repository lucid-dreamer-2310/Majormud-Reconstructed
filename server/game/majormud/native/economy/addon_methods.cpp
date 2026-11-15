#include "addon_methods.hpp"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <new>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";

        // The DLL's imported _atol: optional white space and sign, decimal digits accumulated in the low DWORD without
        // saturation (std::strtol would clamp an oversized number).
        std::int32_t importedAtol(const char *source)
        {
            auto *cursor = reinterpret_cast<const unsigned char *>(source);
            while ((*cursor >= 9 && *cursor <= 13) || *cursor == ' ')
            {
                ++cursor;
            }
            const bool negative = *cursor == '-';
            if (*cursor == '+' || *cursor == '-')
            {
                ++cursor;
            }
            std::uint32_t bits = 0;
            while (*cursor >= '0' && *cursor <= '9')
            {
                bits = bits * 10u + static_cast<std::uint32_t>(*cursor - '0');
                ++cursor;
            }
            return static_cast<std::int32_t>(negative ? 0u - bits : bits);
        }

        std::string cleanAddonCommand(char *text)
        {
            // WGSERVER rmvwht compacts every isspace byte before the DLL copies it.
            char *output = text;
            for (char *cursor = text; *cursor; ++cursor)
            {
                if (!std::isspace(static_cast<unsigned char>(*cursor)))
                {
                    *output++ = *cursor;
                }
            }
            *output = '\0';
            std::string copied(text);
            // Keep the DLL's post-copy CR/LF truncation even though ordinary rmvwht
            // already removes those bytes.
            for (std::size_t index = 0; index < copied.size(); ++index)
            {
                if (copied[index] == '\r' || copied[index] == '\n')
                {
                    copied.resize(index);
                    break;
                }
            }
            return copied;
        }

        template <typename Callback> void for_each_addon(MudAddonRegistry &registry, Callback &&callback)
        {
            // 00473faa/00473ffe/00474021 reread the registration count after each
            // callback, so an add-on registered during this pass is visited too.
            for (std::size_t index = 0; index < std::min(registry.count, registry.addons.size()); ++index)
            {
                if (registry.addons[index])
                {
                    callback(*registry.addons[index]);
                }
            }
        }

    } // namespace

    // 0044f242. Entries are prepended, so later file lines win duplicate IDs.
    void load_addon_command_map(AddonCommandMap &map, const char *path,
                                const std::function<bool(std::size_t)> &allocationGate)
    {
        auto *file = std::fopen(path, "rt");
        if (!file)
        {
            return;
        }
        char line[100]{};
        while (std::fgets(line, sizeof line, file))
        {
            // The DLL allocates a 12-byte node before parsing and skips this line
            // if either its node or later command-name allocation returns null.
            if (allocationGate && !allocationGate(12))
            {
                continue;
            }
            try
            {
                const auto number = importedAtol(line);
                auto *colon = std::strchr(line, ':');
                if (!colon)
                {
                    continue;
                }
                auto command = cleanAddonCommand(colon + 1);
                if (allocationGate && !allocationGate(command.size() + 1))
                {
                    continue;
                }
                AddonCommandName entry{number, std::move(command)};
                map.entries.insert(map.entries.begin(), std::move(entry));
            }
            catch (const std::bad_alloc &)
            {
                // Match a null native allocation: retain earlier nodes and read on.
            }
        }
        std::fclose(file);
    }

    // 0044f32f.
    void clear_addon_command_map(AddonCommandMap &map)
    {
        // Stock frees every name and node before nulling the list head. A fresh
        // vector releases the backing allocation as well as its entries.
        std::vector<AddonCommandName>().swap(map.entries);
    }

    // 0044f364. An empty list triggers one lazy attempt to load WCCADDON.SYS.
    const char *get_addon_command_name(std::int32_t number, AddonCommandMap &map, const char *path)
    {
        if (map.entries.empty())
        {
            load_addon_command_map(map, path);
        }
        for (auto &entry : map.entries)
        {
            if (entry.number == number)
            {
                return entry.command.c_str();
            }
        }
        return nullptr;
    }

    // 0044f3a6.
    bool addon_command_name_matches(const char *query, std::int32_t number, AddonCommandMap &map, TextPrimitives &text,
                                    const char *path)
    {
        const auto *command = get_addon_command_name(number, map, path);
        return command && text.sameas(command, query) != 0;
    }

    // 004175d9. Text used when movement is blocked by an unavailable add-on.
    std::string_view addon_requirement_name(std::uint32_t addon)
    {
        switch (addon)
        {
        case 2:
            return "Dragon's Teeth add-on";
        case 3:
            return "The Cursed Ruins add-on";
        case 4:
            return "MajorMud Guilds (not yet released)";
        case 6:
            return "Terror from Below add-on";
        case 8:
            return "Strangers in the Night add-on";
        case 9:
            return "The Rising Dawn add-on";
        case 12:
            return "The Sands of Time";
        case 13:
            return "MajorMud Quests (not yet released)";
        case 14:
            return "Unnamed (not yet released)";
        case 15:
            return "A call to Arms ";
        case 16:
            return "Savage Lands add-on";
        case 17:
            return "Prophecy of Plague ";
        default:
            return "appropriate addon (and upgrade to the latest MajorMUD Version - most likely not available yet)";
        }
    }

    // 00416e53. IDs 14 and 15 deliberately share feature key 15 and command 8.
    bool addon_is_available(std::uint32_t addon, const char *turnNumber, RegistrationEncodingState &encoding,
                            AddonCommandMap &commands, TextPrimitives &text, const char *path)
    {
        switch (addon)
        {
        case 1:
        case 5:
        case 7:
        case 10:
        case 11:
            return true;
        case 4:
        case 13:
            return false;
        default:
            break;
        }

        const char *secret = nullptr;
        std::int32_t feature = 0;
        std::int32_t commandNumber = 0;
        switch (addon)
        {
        case 2:
            secret = "rojklyqpza";
            feature = 2;
            commandNumber = 1;
            break;
        case 3:
            secret = "jigglewepr";
            feature = 3;
            commandNumber = 2;
            break;
        case 6:
            secret = "sintelbell";
            feature = 6;
            commandNumber = 4;
            break;
        case 8:
            secret = "frittatavc";
            feature = 8;
            commandNumber = 3;
            break;
        case 9:
            secret = "peoriwritz";
            feature = 9;
            commandNumber = 5;
            break;
        case 12:
            secret = "liquidozen";
            feature = 12;
            commandNumber = 6;
            break;
        case 14:
        case 15:
            secret = "trivshocsp";
            feature = 15;
            commandNumber = 8;
            break;
        case 16:
            secret = "wwcrossbil";
            feature = 16;
            commandNumber = 7;
            break;
        case 17:
            secret = "temugingod";
            feature = 17;
            commandNumber = 9;
            break;
        case 18:
            secret = "metrodkrlm";
            feature = 18;
            commandNumber = 10;
            break;
        default:
            return false;
        }

        const auto token = build_feature_registration_token(turnNumber, feature, secret, encoding);
        return token && addon_command_name_matches(token->data(), commandNumber, commands, text, path);
    }

    // 00473a6c.
    int register_mud_addon(MudAddonDescriptor *addon, MudAddonRegistry &registry, AddonRegistrationRuntime &runtime)
    {
        if (!registry.initialized)
        {
            registry.addons.fill(nullptr);
            registry.initialized = true;
        }
        if (!addon || registry.count >= registry.addons.size() || addon->interfaceVersion != 3)
        {
            return 0;
        }

        registry.addons[registry.count++] = addon;
        runtime.showStatus("MajorMUD Addon Found", addon->name);
        return static_cast<int>(registry.count);
    }

    // 00473faa (FUN_00473faa): add-on descriptor callback at native +0x24.
    void append_addon_menus(MudAddonRegistry &registry)
    {
        for_each_addon(registry, [](MudAddonDescriptor &addon) { addon.appendMenu(); });
    }

    // 00473fcd (FUN_00473fcd): callback at +0x28, stopping at the first handler.
    bool addon_handles_command(MudAddonRegistry &registry)
    {
        // 00473fcd checks the current count each time through the loop.
        for (std::size_t index = 0; index < std::min(registry.count, registry.addons.size()); ++index)
        {
            auto *addon = registry.addons[index];
            if (addon && addon->handleCommand())
            {
                return true;
            }
        }
        return false;
    }

    // 00473ffe (FUN_00473ffe): add-on descriptor callback at native +0x30.
    void initialize_mud_addons(MudAddonRegistry &registry)
    {
        for_each_addon(registry, [](MudAddonDescriptor &addon) { addon.initialize(); });
    }

    // 00474021 (FUN_00474021): callback at +0x2c.  A true result means the add-on
    // appended text to the shared output buffer, which is then flushed to viewer.
    void append_addon_user_descriptions(int describedUser, int viewingUser, MudAddonRegistry &registry,
                                        BufferedGameOutput &output)
    {
        for_each_addon(registry,
                       [&](MudAddonDescriptor &addon)
                       {
                           if (addon.appendUserDescription && addon.appendUserDescription(describedUser))
                           {
                               output.tell_user(viewingUser);
                           }
                       });
    }

    // 00473ae1.
    bool addon_adding_life_to_user(int user, AddonPlayerRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return false;
        }

        bool loadedTemporarily = false;
        if (player->bbsName[0] == '\0')
        {
            if (!runtime.loadPlayer(user))
            {
                return false;
            }
            loadedTemporarily = true;
        }

        bool changed = false;
        if (player->name[0] != '\0')
        {
            // Native INC WORD wraps at 16 bits before the signed clamp.
            std::uint16_t lifeBits;
            std::memcpy(&lifeBits, &player->livesRemaining, sizeof lifeBits);
            ++lifeBits;
            std::memcpy(&player->livesRemaining, &lifeBits, sizeof lifeBits);
            if (player->livesRemaining > 9)
            {
                player->livesRemaining = 9;
            }
            runtime.savePlayer(user);
            changed = true;
        }
        if (loadedTemporarily)
        {
            runtime.clearPlayer(user);
        }
        return changed;
    }

    // 00473f21.
    bool addon_adjust_user_wealth(int user, std::uint32_t copper, AddonPlayerRuntime &runtime, CurrencyRates rates)
    {
        auto *player = runtime.get_player(user);
        if (!player || copper == 0)
        {
            return false;
        }

        bool loadedTemporarily = false;
        if (player->bbsName[0] == '\0')
        {
            if (!runtime.loadPlayer(user))
            {
                return false;
            }
            loadedTemporarily = true;
        }

        bool adjusted = false;
        if (player->name[0] != '\0')
        {
            Currency request{};
            request.copper = copper;
            const CurrencyNames unusedNames{};
            adjusted = deduct_currency(user, request, false, runtime, runtime, unusedNames, rates);
            runtime.savePlayer(user);
        }
        if (loadedTemporarily)
        {
            runtime.clearPlayer(user);
        }
        return adjusted;
    }

    // 00473680.
    void deposit_gangleaders_account(ShopRecord *shop, std::uint32_t copper, BankbookCache *bankbooks,
                                     GangShopDepositRuntime &runtime)
    {
        if (!shop || copper == 0)
        {
            return;
        }

        const int user = runtime.currentUser();
        const char *accountBegin = shop->gangLeaderAccountAt128;
        const auto *accountEnd = std::find(accountBegin, accountBegin + sizeof shop->gangLeaderAccountAt128, '\0');
        const std::string account(accountBegin, accountEnd);
        auto *book = runtime.getGangLeaderBankbook(bankbooks, account.c_str());
        if (book)
        {
            const auto previous = book->cash;
            const auto updated = static_cast<std::uint32_t>(previous + copper);
            if (updated > previous)
            {
                book->cash = updated;
                book->dirty = 1;
                if (runtime.diagnosticMode(user) != 0)
                {
                    runtime.append(clearWhite);
                    runtime.append("GANGSHOP DEPOSIT : " + account + " : " + std::to_string(copper) +
                                   " copper farthings.\r");
                    runtime.tell_user(user);
                    runtime.clrprf();
                }
            }
            else if (runtime.diagnosticMode(user) != 0)
            {
                runtime.append(brightRed);
                runtime.append("Account balance for " + account + " at or near maximum. BALANCE " +
                               std::to_string(previous) + "\r");
                runtime.tell_user(user);
            }
        }
        else if (runtime.diagnosticMode(user) != 0)
        {
            runtime.append(brightRed);
            runtime.append("No bankbook found for " + account + ". Purchase deposit failed!\r");
            runtime.tell_user(user);
        }

        runtime.savePlayer(user);
        if (bankbooks)
        {
            runtime.saveAllBankbooks(*bankbooks);
        }
        else
        {
            runtime.showStatus("Saving error", "No bankbooks");
        }
    }

    // 0040505a. fgets uses a 99-byte limit for the native 100-byte stack buffer;
    // each returned chunk is followed by the explicit carriage return in "%s\r".
    void display_addon_codes(AddonCodesRuntime &runtime, const char *path)
    {
        auto *file = std::fopen(path, "rt");
        if (!file)
        {
            runtime.append("No codes defined yet.\r");
        }
        else
        {
            runtime.append("Current codes:\r");
            char line[100]{};
            while (std::fgets(line, 99, file))
            {
                runtime.appendStringCarriageReturn(line);
            }
            std::fclose(file);
        }
        runtime.append("Add code for which addon? (x=exit):");
        runtime.setCurrentUserSubstate(0x19);
        runtime.tell_user(runtime.currentUser());
    }

} // namespace wccmmud
