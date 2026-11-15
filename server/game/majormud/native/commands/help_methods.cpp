#include "help_methods.hpp"

#include <cstdio>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        constexpr auto topicsPrefix = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto topicsHeading = "The following help topics are currently available: \r";
        constexpr auto sentinel = "Help ?";

        bool matches(const char *query, const char *choices, HelpRuntime &runtime)
        {
            return query && choices && ljnsame(query, choices, runtime) != 0;
        }

        void append_experience_row(std::int32_t level, const Experience &required, HelpRuntime &runtime)
        {
            char amount[32]{};
            if (required.billions == 0)
            {
                std::snprintf(amount, sizeof amount, "%u", static_cast<unsigned>(required.remainder));
            }
            else
            {
                std::snprintf(amount, sizeof amount, "%u%09u", static_cast<unsigned>(required.billions),
                              static_cast<unsigned>(required.remainder));
            }
            char line[64]{};
            std::snprintf(line, sizeof line, "  %2d     %s\r", level + 1, amount);
            runtime.append(line);
        }

        bool display_experience_help(HelpRuntime &runtime)
        {
            const auto *player = runtime.get_player(runtime.currentUser());
            if (!player)
            {
                return false;
            }

            const ClassRecord *profession = nullptr;
            if (runtime.argumentCount() == 3)
            {
                profession = runtime.get_class_data(static_cast<std::uint32_t>(runtime.atol(runtime.argument(2))));
            }
            else
            {
                profession = runtime.get_class_data(player->classId);
            }
            const auto *race = runtime.get_race_data(player->raceId);
            if (!profession || !race)
            {
                return false;
            }

            runtime.append("\rLevel   Experience\r");
            runtime.append("-----   ----------\r");
            auto first = std::int32_t{1};
            auto last = std::int32_t{10};
            if (player->level > 5)
            {
                first = static_cast<std::int32_t>(player->level) - 4;
                last = static_cast<std::int32_t>(player->level) + 5;
            }
            // 0044bb93/0044bbca reload both modifiers separately for the legacy
            // diagnostic and structured row, including changes made by callbacks.
            const auto modifier = [&]
            {
                return static_cast<std::int32_t>(profession->experienceModifierAt24) +
                       static_cast<std::int32_t>(race->experienceModifierAt62);
            };
            for (auto level = first; level <= last; ++level)
            {
                if (runtime.diagnosticsEnabled(runtime.currentUser()))
                {
                    char diagnostic[64]{};
                    std::snprintf(diagnostic, sizeof diagnostic, "  %2d     %u\r", level + 1,
                                  static_cast<unsigned>(calc_exp_needed(level, modifier(), runtime.experienceTrace())));
                    runtime.append(diagnostic);
                }
                append_experience_row(level, new_calc_exp_needed(level, modifier()), runtime);
                runtime.tell_user(runtime.currentUser());
            }
            return true;
        }

        void display_topic_list(HelpRuntime &runtime)
        {
            // Two native prf calls.
            runtime.append(topicsPrefix);
            runtime.append(topicsHeading);
            runtime.tell_user(runtime.currentUser());

            auto width = std::size_t{0};
            for (std::int32_t optionNumber = 2, attempts = 0; attempts < 1000; optionNumber += 2, ++attempts)
            {
                auto option = runtime.stringOption(optionNumber);
                if (!option)
                {
                    continue;
                }

                if (runtime.sameas(option->c_str(), sentinel) != 0)
                {
                    width += option->size() + 1;
                    if (width > 79)
                    {
                        runtime.append("\r");
                        width = 0;
                    }
                    runtime.append(*option + ".\r"); // one native prf("%s.\r")
                    runtime.tell_user(runtime.currentUser());
                    break;
                }

                if (const auto *after = runtime.skpwrd(option->c_str()))
                {
                    const auto offset = static_cast<std::size_t>(after - option->c_str());
                    if (offset <= option->size())
                    {
                        option->resize(offset);
                    }
                }
                width += option->size() + 2;
                if (width > 79)
                {
                    runtime.append("\r");
                    width = option->size() + 2;
                }
                runtime.append(*option + ", "); // one native prf("%s, ")
                runtime.tell_user(runtime.currentUser());
            }
        }

    } // namespace

    void HelpRuntime::displayClassList()
    {
        display_class_list(true, *this, *this);
    }

    void HelpRuntime::displayRaceList()
    {
        display_race_list(true, *this, *this);
    }

    void HelpRuntime::displayConversionRates(const CurrencyRates &rates, const CurrencyNames &currencyNames)
    {
        display_conversion_rates(currentUser(), rates, currencyNames, *this);
    }

    void HelpRuntime::displayListOfActions(const ActionNameIndex &actions)
    {
        display_list_of_actions(actions, *this);
    }

    // 0044b880. The native routine scans at most 1,000 string-table pairs. Its
    // "Help ?" entry is the sentinel that distinguishes an unknown topic from a
    // truncated/missing table. Owned strings replace stgopt/galfree allocations.
    void help_text(const char *topic, HelpRuntime &runtime, const ActionNameIndex &actions, const CurrencyRates &rates,
                   const CurrencyNames &currencyNames)
    {
        runtime.configureHelpPaging(runtime.currentUser());

        if (!topic)
        {
            runtime.appendInitialHelpMessage();
            runtime.tell_user(runtime.currentUser());
            return;
        }
        if (matches(topic, "Topics", runtime))
        {
            display_topic_list(runtime);
            return;
        }

        // 0 = no result yet, 1 = displayed, 2 = reached the table sentinel.
        std::uint8_t result = 0;
        for (std::int32_t optionNumber = 2, attempts = 0; result == 0 && attempts < 1000; optionNumber += 2, ++attempts)
        {
            auto option = runtime.stringOption(optionNumber);
            if (!option)
            {
                continue;
            }
            if (matches(topic, option->c_str(), runtime))
            {
                runtime.appendIndexedHelpMessage(optionNumber + 1);
                runtime.append("\r");
                runtime.tell_user(runtime.currentUser());
                result = 1;
            }
            if (runtime.sameas(option->c_str(), sentinel) != 0 && result == 0)
            {
                result = 2;
            }
        }

        if (matches(topic, "Experience xp exp. exps", runtime))
        {
            if (display_experience_help(runtime))
            {
                result = 1;
            }
        }
        else if (matches(topic, "classes", runtime))
        {
            runtime.displayClassList();
            result = 1;
        }
        else if (matches(topic, "races", runtime))
        {
            runtime.displayRaceList();
            result = 1;
        }
        else if (matches(topic, "conversion exchange rates", runtime))
        {
            runtime.displayConversionRates(rates, currencyNames);
            result = 1;
        }
        else if (matches(topic, "actions", runtime))
        {
            runtime.displayListOfActions(actions);
            result = 1;
        }

        if (result == 2)
        {
            runtime.append("Sorry, no help is available for that topic!\r");
            runtime.tell_user(runtime.currentUser());
        }
    }

} // namespace wccmmud
