#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_set>
#include <utility>
#include <vector>

class AiOpportunityFire {
public:
    using KnownUnits = std::unordered_set<std::uint32_t>;
    using Opponents = std::vector<std::pair<int, bool>>;
    struct Decision { bool fire; bool knownCarrier; };

    static bool knownOpponent(bool isAI, int difficulty, bool atWar) {
        return (!isAI && difficulty != 0) || atWar;
    }
    static bool unknownOpponent(int attackAttribute) { return attackAttribute > 100; }

    // Value-only data. Swapping returns the previous buffer to the publisher.
    void publish(bool unknown, Opponents& current, std::shared_ptr<const KnownUnits> units) {
        std::lock_guard<std::mutex> lock(mutex);
        fireOnUnknown = unknown;
        opponents.swap(current);
        knownUnits = std::move(units);
    }

    Decision decide(int player, bool carrying, std::uint32_t carrier) const {
        std::lock_guard<std::mutex> lock(mutex);
        bool fire = fireOnUnknown;
        for (const auto& opponent : opponents) {
            if (opponent.first == player) { fire = opponent.second; break; }
        }
        return {fire, carrying && knownUnits && knownUnits->count(carrier) != 0};
    }
private:
    mutable std::mutex mutex;
    bool fireOnUnknown = false;
    Opponents opponents;
    std::shared_ptr<const KnownUnits> knownUnits;
};
