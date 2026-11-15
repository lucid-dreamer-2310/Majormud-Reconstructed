#include "monster_runtime.hpp"
#include "monster_movement.hpp"
#include "player_command_runtime.hpp"
#include "quarter4_command_runtime.hpp"

namespace wccmmud::runtime
{
    namespace
    {
        class MonsterMovementAdapter final : public MonsterMoveRuntime
        {
            public:
                MonsterMovementAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                       std::string &output)
                    : world_(world), random_(random), host_(host), output_(output)
                {
                }

                MonsterRecord *mutableMonster(std::uint32_t number) override
                {
                    return world_.activeMonsterForUpdate(number);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return world_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.get_known_monster_data(number);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                void append(std::string_view text) override
                {
                    output_.append(text);
                }

                void tell_user(int user) override
                {
                    host_.emit(user, output_);
                    output_.clear();
                }

                void clrprf() override
                {
                    output_.clear();
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int first, int second, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    broadcastQuarter4Room(world_, output_, map, room, first, second, visibility, blind, prompt, colour,
                                          host_);
                    output_.clear();
                }

            private:
                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                std::string &output_;
        };
    } // namespace

    std::uint8_t moveWorldMonster(WorldRuntime &world, std::uint32_t monster, int direction, int notifiedUser,
                                  bool followerMove, RandomSource &random, PlayerCommandHost &host, std::string &output)
    {
        MonsterMovementAdapter adapter(world, random, host, output);
        return move_monster(monster, direction, notifiedUser, followerMove, adapter);
    }
} // namespace wccmmud::runtime
