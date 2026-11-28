#pragma once

// The stock attack tiers use eighths, quarters and halves. The later tiers
// start at 62.5% and add two percentage points per level (research.h).
inline int CombatResearchAttackBonus( int base, int level )
{
    if ( level <= 3 )
        return base >> ( 4 - (level < 0 ? 0 : level) );
    const int perThousand = 625 + 20 * ( (level > 8 ? 8 : level) - 4 );
    return static_cast<int>( static_cast<long long>( base ) * perThousand / 1000 );
}
