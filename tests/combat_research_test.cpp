#include "../enations_latest/src/combat_research.h"
#include <cstdio>

int main()
{
    const int expected[] = {62, 125, 250, 500, 625, 645, 665, 685, 705};
    for (int tier = 0; tier <= 8; ++tier) {
        const int bonus = CombatResearchAttackBonus(1000, tier);
        if (bonus != expected[tier]) {
            std::fprintf(stderr, "tier %d produced %d instead of %d\n", tier, bonus, expected[tier]);
            return 1;
        }
    }
    return 0;
}
