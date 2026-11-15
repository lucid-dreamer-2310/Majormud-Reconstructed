#pragma once

#include "action_helpers.hpp"
#include "record_caches.hpp"
#include "runtime_helpers.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace wccmmud
{

    void display_class_list(bool namesOnly, RecordDatabase &database, BufferedGameOutput &output);
    void display_race_list(bool namesOnly, RecordDatabase &database, BufferedGameOutput &output);

    class HelpRuntime : public ActionListOutput,
                        public PlayerRecords,
                        public ClassRecords,
                        public RaceRecords,
                        public RecordDatabase,
                        public TextPrimitives
    {
        public:
            // Host string-table entries are paired: an option string at each even
            // index and its printable help message at the following odd index.
            virtual std::optional<std::string> stringOption(std::int32_t index) = 0;
            virtual void appendInitialHelpMessage() = 0;
            virtual void appendIndexedHelpMessage(std::int32_t messageNumber) = 0;

            // btuxnf(user, 0, -19, 0x17, "Hit any key to continue...").
            virtual void configureHelpPaging(int user) = 0;
            virtual std::int32_t argumentCount() const = 0;
            virtual const char *argument(std::int32_t index) const = 0;
            virtual std::int32_t atol(const char *text) const = 0;
            virtual bool diagnosticsEnabled(int user) const = 0;

            virtual ExperienceTrace *experienceTrace()
            {
                return nullptr;
            }

            // Verified children of the special topics, separable so a check can record them; the defaults call the
            // production displays.
            virtual void displayClassList();
            virtual void displayRaceList();
            virtual void displayConversionRates(const CurrencyRates &rates, const CurrencyNames &currencyNames);
            virtual void displayListOfActions(const ActionNameIndex &actions);
    };

    // 0044b880. Display the main help page, enumerate help topics, display a
    // matched host message, or route one of the generated special topics.
    void help_text(const char *topic, HelpRuntime &runtime, const ActionNameIndex &actions,
                   const CurrencyRates &rates = {}, const CurrencyNames &currencyNames = {});

} // namespace wccmmud
