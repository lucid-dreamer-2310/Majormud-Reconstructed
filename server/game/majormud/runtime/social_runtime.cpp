#include "social_runtime.hpp"

#include "chat_command_methods.hpp"
#include "group_command_methods.hpp"
#include "player_methods.hpp"
#include "native_colour_palette.hpp"
#include "world_runtime.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>

namespace wccmmud::runtime
{
    namespace
    {

        std::string lower(std::string_view value)
        {
            std::string result(value);
            std::transform(result.begin(), result.end(), result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return result;
        }

        class SocialAdapter final : public ChatCommandRuntime, public PrivateMessageRuntime, public GroupCommandRuntime
        {
            public:
                SocialAdapter(WorldRuntime &world, std::vector<SocialPeer> &peers, const std::string &input,
                              const std::function<std::string(std::string_view)> &terminal,
                              const std::function<std::string(int)> &prompt, const ForgetLists &forgottenUsers,
                              int currentUser)
                    : user_(currentUser), world_(world), peers_(peers), input_(input), terminal_(terminal),
                      prompt_(prompt), forgottenUsers_(forgottenUsers)
                {
                    std::size_t position = 0;
                    while (position < input_.size())
                    {
                        const auto start = input_.find_first_not_of(" \t", position);
                        if (start == std::string::npos)
                        {
                            break;
                        }
                        const auto end = input_.find_first_of(" \t", start);
                        words_.push_back(input_.substr(start, end - start));
                        if (end == std::string::npos)
                        {
                            break;
                        }
                        position = end + 1;
                    }
                    if (words_.size() > 1)
                    {
                        const auto first = input_.find(words_[0]);
                        const auto start = input_.find_first_not_of(" \t", first + words_[0].size());
                        if (start != std::string::npos)
                        {
                            rest_ = input_.substr(start);
                        }
                    }
                    if (words_.size() > 2)
                    {
                        const auto second = input_.find(words_[1], input_.find(words_[0]) + words_[0].size());
                        const auto start = input_.find_first_not_of(" \t", second + words_[1].size());
                        if (start != std::string::npos)
                        {
                            afterRecipient_ = input_.substr(start);
                        }
                    }
                }

                int currentUser() const override
                {
                    return user_;
                }

                int terminalCount() const override
                {
                    return static_cast<int>(peers_.size());
                }

                HostUserView usroff(int user) override
                {
                    return valid(user) ? HostUserView{0, 1, 0x82} : HostUserView{};
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                }

                std::uint8_t runtimeState(int) const override
                {
                    return 0;
                }

                PlayerRecord *get_player(int user) override
                {
                    return valid(user) ? peers_[static_cast<std::size_t>(user)].player : nullptr;
                }

                void append(std::string_view text) override
                {
                    if (cursor_ + text.size() > buffer_.size())
                    {
                        buffer_.resize(cursor_ + text.size());
                    }
                    std::copy(text.begin(), text.end(), buffer_.begin() + static_cast<std::ptrdiff_t>(cursor_));
                    cursor_ += text.size();
                }

                void tell_user(int user) override
                {
                    if (valid(user))
                    {
                        *peers_[static_cast<std::size_t>(user)].output +=
                            terminal_(std::string_view(buffer_.data(), cursor_));
                    }
                    cursor_ = 0;
                }

                void clrprf() override
                {
                    cursor_ = 0;
                }

                std::size_t markOutput() const override
                {
                    return cursor_;
                }

                void rewindOutput(std::size_t mark) override
                {
                    if (mark > buffer_.size())
                    {
                        throw std::runtime_error("Invalid social buffer mark");
                    }
                    cursor_ = mark;
                }

                void prfPrompt(int user) override
                {
                    append(prompt_(user));
                }

                std::int32_t maximumColourCategory() const override
                {
                    return 14;
                }

                std::string_view colourSequence(std::uint8_t category, std::uint8_t palette) const override
                {
                    return nativeColourSequence(category, palette);
                }

                void transmit(int user, std::string_view bytes) override
                {
                    if (valid(user))
                    {
                        *peers_[static_cast<std::size_t>(user)].output += terminal_(bytes);
                    }
                }

                int argumentCount() const override
                {
                    return static_cast<int>(words_.size());
                }

                const char *argument(std::size_t index) const override
                {
                    if (restored_ && index == 1 && words_.size() > 1)
                    {
                        return rest_.c_str();
                    }
                    if (restored_ && index == 2 && words_.size() > 2)
                    {
                        return afterRecipient_.c_str();
                    }
                    return index < words_.size() ? words_[index].c_str() : "";
                }

                const char *argument(int index) const override
                {
                    return index < 0 ? "" : argument(static_cast<std::size_t>(index));
                }

                void rstrin() override
                {
                    restored_ = true;
                }

                const char *input() const override
                {
                    return input_.c_str();
                }

                bool gossipRestricted(int) const override
                {
                    return false;
                }

                bool auctionRestricted(int) const override
                {
                    return false;
                }

                bool profanityFilterEnabled() const override
                {
                    return world_.settings.profanityFilter;
                }

                bool containsProfanity(const char *text) override
                {
                    return world_.profanity.match(text) != 0;
                }

                int getUserNumber(const char *name, bool exact) override
                {
                    if (!name || !*name)
                    {
                        return -1;
                    }
                    const auto wanted = lower(name);
                    int found = -1;
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        const auto *player = get_player(user);
                        if (!player)
                        {
                            continue;
                        }
                        const auto full = lower(player->name);
                        const auto account = lower(player->bbsName);
                        const auto firstEnd = full.find(' ');
                        const auto first = full.substr(0, firstEnd);
                        const bool match = exact ? (full == wanted || first == wanted || account == wanted)
                                                 : (full.rfind(wanted, 0) == 0 || first.rfind(wanted, 0) == 0 ||
                                                    account.rfind(wanted, 0) == 0);
                        if (match)
                        {
                            if (found != -1)
                            {
                                return -2;
                            }
                            found = user;
                        }
                    }
                    return found;
                }

                bool isUserForgotten(int user, int otherUser) override
                {
                    if (user < 0 || static_cast<std::size_t>(user) >= forgottenUsers_.heads.size())
                    {
                        return false;
                    }
                    auto &players = static_cast<PlayerRecords &>(static_cast<ChatCommandRuntime &>(*this));
                    auto &text = static_cast<TextPrimitives &>(static_cast<GroupCommandRuntime &>(*this));
                    return wccmmud::is_user_forgotten(user, otherUser, forgottenUsers_, players, text);
                }

                std::string_view userColourPrefix(std::uint8_t palette) const override
                {
                    return nativeColourSequence(13, palette);
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded1, int excluded2, int, std::uint8_t,
                               std::uint8_t, std::uint8_t) override
                {
                    const auto message = terminal_(std::string_view(buffer_.data(), cursor_));
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        const auto *player = get_player(user);
                        if (user != excluded1 && user != excluded2 && player && player->mapNumber == map &&
                            player->roomNumber == room)
                        {
                            *peers_[static_cast<std::size_t>(user)].output += message;
                        }
                    }
                    clrprf();
                }

                void removeFromGroup(int) override
                {
                    throw std::runtime_error("Social following is not connected");
                }

                std::int16_t sameto(const char *query, const char *value) override
                {
                    if (!query || !value)
                    {
                        return 0;
                    }
                    const auto a = lower(query), b = lower(value);
                    // Match the same imported SAMETO contract as the shared world adapter.
                    return b.rfind(a, 0) == 0 ? 1 : 0;
                }

                std::int16_t sameas(const char *first, const char *second) override
                {
                    return first && second && lower(first) == lower(second) ? 1 : 0;
                }

                const char *skpwrd(const char *text) override
                {
                    while (*text && *text != ' ')
                    {
                        ++text;
                    }
                    return text;
                }

                const char *skpwht(const char *text) override
                {
                    while (*text == ' ')
                    {
                        ++text;
                    }
                    return text;
                }

                std::uint32_t findActionTarget(std::uint32_t, std::uint32_t, const char *, std::int32_t &,
                                               std::uint32_t &, std::int32_t &, std::uint32_t) override
                {
                    throw std::runtime_error("Social target search is not connected");
                }

                void tellGroup(std::uint8_t group, int excludedUser) override
                {
                    const auto message = terminal_(std::string_view(buffer_.data(), cursor_));
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        if (valid(user) && user != excludedUser &&
                            get_group_id(user, static_cast<GroupCommandRuntime &>(*this)) == group)
                        {
                            *peers_[static_cast<std::size_t>(user)].output += message;
                        }
                    }
                    clrprf();
                }

                void tellRoom(std::uint32_t map, std::uint32_t room, int excluded) override
                {
                    tell_room(map, room, excluded, -1, 0, 1, 1, 0xff);
                }

                void savePlayer(int) override
                {
                }

                void clearGroupMessageState(int) override
                {
                }

                bool say(std::string_view message)
                {
                    auto *speaker = get_player(currentUser());
                    if (!speaker)
                    {
                        return false;
                    }
                    *peers_[currentUser()].output += "You say \"" + std::string(message) + "\"\r\n";
                    for (int user = 0; user < terminalCount(); ++user)
                    {
                        if (user == currentUser())
                        {
                            continue;
                        }
                        const auto *player = get_player(user);
                        if (player && player->roomNumber == speaker->roomNumber &&
                            player->mapNumber == speaker->mapNumber)
                        {
                            *peers_[static_cast<std::size_t>(user)].output +=
                                std::string(speaker->name) + " says \"" + std::string(message) + "\"\r\n";
                        }
                    }
                    return true;
                }

                bool joinChannel()
                {
                    if (words_.size() < 2)
                    {
                        return false;
                    }
                    char *end = nullptr;
                    const auto number = std::strtol(words_[1].c_str(), &end, 10);
                    if (!end || *end || number < 1 || number > 255)
                    {
                        return false;
                    }
                    auto *player = get_player(currentUser());
                    auto &groupRuntime = static_cast<GroupCommandRuntime &>(*this);
                    const auto old = get_group_id(currentUser(), groupRuntime);
                    if (old)
                    {
                        append(std::string(player->name) + " just left your channel (" + std::to_string(old) + ")\r");
                        tellGroup(old, currentUser());
                    }
                    set_group_id(currentUser(), static_cast<std::uint8_t>(number), groupRuntime);
                    append(std::string(player->name) + " just joined your channel (" + std::to_string(number) + ")\r");
                    tellGroup(static_cast<std::uint8_t>(number), currentUser());
                    append("You just joined channel " + std::to_string(number) + ".\r");
                    tell_user(currentUser());
                    return true;
                }

                bool leaveChannel()
                {
                    auto *player = get_player(currentUser());
                    auto &groupRuntime = static_cast<GroupCommandRuntime &>(*this);
                    const auto group = get_group_id(currentUser(), groupRuntime);
                    if (!player || !group || words_.size() > 1 || player->followingUserAt6AA != -1)
                    {
                        return false;
                    }
                    append(std::string(player->name) + " just left your group (" + std::to_string(group) + ")\r");
                    tellGroup(group, currentUser());
                    append("You just left group " + std::to_string(group) + ".\r");
                    tell_user(currentUser());
                    set_group_id(currentUser(), 0, groupRuntime);
                    return true;
                }

            private:
                bool valid(int user) const
                {
                    return user >= 0 && user < terminalCount() && peers_[static_cast<std::size_t>(user)].player &&
                           peers_[static_cast<std::size_t>(user)].output;
                }

                int user_;
                WorldRuntime &world_;
                std::vector<SocialPeer> &peers_;
                const std::string &input_;
                const std::function<std::string(std::string_view)> &terminal_;
                const std::function<std::string(int)> &prompt_;
                const ForgetLists &forgottenUsers_;
                std::vector<std::string> words_;
                std::string rest_, afterRecipient_, buffer_;
                std::size_t cursor_ = 0;
                bool restored_ = false;
        };

    } // namespace

    bool handleSocialCommand(WorldRuntime &world, std::vector<SocialPeer> &peers, int command, const std::string &input,
                             const std::function<std::string(std::string_view)> &terminal,
                             const std::function<std::string(int)> &prompt, const ForgetLists &forgottenUsers,
                             int currentUser)
    {
        if (currentUser < 0 || static_cast<std::size_t>(currentUser) >= peers.size() || !peers[currentUser].player)
        {
            return false;
        }
        SocialAdapter adapter(world, peers, input, terminal, prompt, forgottenUsers, currentUser);
        auto *sender = peers[currentUser].player;
        switch (command)
        {
        case 0x7e:
            return cmd_gossip(*sender, adapter);
        case 0x80:
            return cmd_auction(*sender, adapter);
        case 0x29:
            return cmd_whisper(sender, static_cast<ChatCommandRuntime &>(adapter), adapter);
        case 0x7d:
            return cmd_direct_message(sender, static_cast<ChatCommandRuntime &>(adapter), adapter);
        case 0x2b:
            if (cmd_broadcast(sender, adapter))
            {
                return true;
            }
            return adapter.say(input);
        case 0x2a:
            return adapter.joinChannel();
        case 0x38:
            return adapter.leaveChannel();
        default:
            if (!input.empty() && input[0] == '.')
            {
                return adapter.say(input.substr(1));
            }
            return false;
        }
    }

} // namespace wccmmud::runtime
