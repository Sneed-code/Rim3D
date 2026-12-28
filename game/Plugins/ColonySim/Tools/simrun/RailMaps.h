#pragma once

#include "ColonySim/Defs.h"

#include <memory>
#include <string>

// simrun --rail DIR [--seed N]: visits every station of a world's railway and some tiles it passes through, and draws each map from
// above with its track, platforms, roads, town and trains (docs/design/railway.md "Looking at it").
namespace railmaps {

int run(unsigned long long seed, const std::string& dir, bool check, std::shared_ptr<const colony::DefDatabase> defs, bool home);

}  // namespace railmaps
