#pragma once

#include "database_update_dispatch.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace wccmmud::runtime
{

    // Host-owned logical rows produced from a manifest-checked conversion of the
    // exact pending DAT. The native poller still owns key ordering and timing.
    bool loadUpdateLogicalSource(const std::filesystem::path &dat, const std::filesystem::path &sidecar,
                                 std::vector<UpdateImportRecord> &records, std::string &error);

} // namespace wccmmud::runtime
