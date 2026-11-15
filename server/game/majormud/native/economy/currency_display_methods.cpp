#include "currency_display_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kErasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr std::string_view kGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr std::string_view kCyan = "\x1b[[\x1b[36m| \b \b \b]";

        void appendCoin(BufferedGameOutput &output, std::uint32_t amount, std::string_view name, bool &printed)
        {
            if (amount == 0)
            {
                return;
            }
            if (printed)
            {
                output.append(", ");
            }
            output.append(std::to_string(amount));
            output.append(" ");
            output.append(name);
            printed = true;
        }

    } // namespace

    // 0043c9c4. The first currency name comes from a configurable global. IDA
    // shows the name pointer surviving spr() as prf()'s second "%s" argument.
    bool display_player_money(int user, const PlayerRecord *player, PlayerRecords &players, const CurrencyNames &names,
                              BufferedGameOutput &output, CurrencyRates rates)
    {
        if (!player)
        {
            return false;
        }
        output.append(kErasePrompt);
        output.append(kWhite);
        output.append("You have ");
        bool printed = false;
        // 0043CA0F pushes DAT_00482CDC, the single configured runic name.
        appendCoin(output, player->runic, names.plural[4], printed);
        appendCoin(output, player->platinum,
                   proper_currency_name(static_cast<std::int32_t>(player->platinum), 3, names), printed);
        appendCoin(output, player->gold, proper_currency_name(static_cast<std::int32_t>(player->gold), 2, names),
                   printed);
        appendCoin(output, player->silver, proper_currency_name(static_cast<std::int32_t>(player->silver), 1, names),
                   printed);
        appendCoin(output, player->copper, proper_currency_name(static_cast<std::int32_t>(player->copper), 0, names),
                   printed);
        if (printed)
        {
            output.append(".\r");
            output.append(kGreen);
            output.append("Wealth: ");
            output.append(kCyan);
            output.append(std::to_string(get_user_currency(user, players, rates)));
            output.append(" copper farthings\r");
        }
        else
        {
            output.append("No money!\r");
        }
        output.tell_user(user);
        return true;
    }

} // namespace wccmmud
