#pragma once

#include "dat_store.hpp"

#include <string>

namespace wccmmud::runtime
{

    std::string renderItemDescriptionRaw(const DatStore &data, const ItemDefinition &item);

} // namespace wccmmud::runtime
