#pragma once

#include "status_runtime.hpp"

#include <string>

namespace wccmmud::runtime
{

    // WGSERVER-wrapped output from the recovered native inventory renderer.
    std::string renderInventoryRaw(const DatStore &data, const StatusCharacterView &character,
                                   const CurrencyNames &names);

} // namespace wccmmud::runtime
