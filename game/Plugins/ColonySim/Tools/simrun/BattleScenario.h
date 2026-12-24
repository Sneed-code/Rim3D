// The big battle check (docs/design/big-battles.md): `simrun --battle 200 --seeds 4`.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace colony {
class DefDatabase;
}

namespace battlescenario {

// Fights the Debug battle with `perSide` fighters a side on each seed until a side has nobody left standing or `maxSteps`
// is up (`allies`: about this many of a friendly faction come to help the first side, and the run goes on until they are home; `commanded`: the first side is the player's, sent in with one squad attack-move), and prints what a step cost (average, 99th percentile, worst) and how the fight went: who won, losses, shots,
// how much of the time gunmen stood in cover, the parts they played, who got stuck. Fails (1) if the average step of all
// seeds costs more than `budgetMs` (0: no budget).
int run(uint64_t firstSeed, int seeds, int perSide, bool commanded, int allies, int commanders, const std::string& style, bool orders, int maxSteps, double budgetMs, std::shared_ptr<const colony::DefDatabase> defs);

}  // namespace battlescenario
