#pragma once

#include "status_runtime.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace wccmmud::runtime
{

    std::string renderShopListRaw(const DatStore &data, const ShopDefinition &shop,
                                  const StatusCharacterView &character,
                                  const std::unordered_map<std::int32_t, std::uint16_t> &purchases,
                                  const CurrencyNames &names);

} // namespace wccmmud::runtime
