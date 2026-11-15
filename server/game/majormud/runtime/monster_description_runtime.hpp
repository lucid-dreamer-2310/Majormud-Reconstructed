#pragma once

#include "dat_store.hpp"
#include "game_methods.hpp"

namespace wccmmud::runtime
{

    std::string renderMonsterDescriptionRaw(const DatStore &data, const MonsterDefinition &definition,
                                            std::int32_t hitPoints, MessageCache *sharedMessages = nullptr);

} // namespace wccmmud::runtime
