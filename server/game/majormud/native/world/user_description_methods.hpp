#pragma once

#include "addon_methods.hpp"
#include "long_text_methods.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{

class UserDescriptionRuntime : public LongTextRuntime,
                               public PlayerRecords,
                               public SpellRecords,
                               public ItemRecords,
                               public RaceRecords,
                               public ClassRecords,
                               public UserAbilities
{
    public:
        virtual std::uint8_t diagnosticMode(int user) const = 0;
        virtual std::string raceName(std::uint32_t number) = 0;
        virtual std::string className(std::uint32_t number) = 0;
        virtual void internalError(std::string_view message, int user) = 0;
};

void display_user_desc(int describedUser, MessageCache &messages, TextBlockTable &textBlocks, MudAddonRegistry &addons,
                       UserDescriptionRuntime &runtime);

} // namespace wccmmud
