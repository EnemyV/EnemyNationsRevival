#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../enations_latest/src/ai_opportunity_fire.h"
#include <atomic>
#include <cassert>
#include <thread>

int main() {
    using Policy = AiOpportunityFire;
    for (int difficulty = 0; difficulty < 4; ++difficulty) {
        for (bool war : {false, true}) {
            assert(Policy::knownOpponent(true, difficulty, war) == war);
            assert(Policy::knownOpponent(false, difficulty, war) == (war || difficulty > 0));
        }
    }
    assert(!Policy::unknownOpponent(100) && Policy::unknownOpponent(101));
    auto manager = std::make_shared<Policy>();
    std::weak_ptr<Policy> seat = manager;
    auto ids = std::make_shared<Policy::KnownUnits>();
    ids->insert(17);
    Policy::Opponents decisions{{3, false}};
    manager->publish(true, decisions, ids);
    assert(!manager->decide(3, true, 17).fire);
    assert(manager->decide(9, true, 17).knownCarrier);
    assert(!manager->decide(9, false, 17).knownCarrier);
    assert(!manager->decide(9, true, 18).knownCarrier);
    assert(manager->decide(9, true, 17).fire);

    // A lookup must see one whole publication while the worker changes both fields.
    std::atomic<bool> done{false};
    std::thread worker([&] {
        for (int i = 0; i < 1000; ++i) {
            const bool active = (i % 2) == 0;
            decisions = {{3, !active}};
            manager->publish(active, decisions, active ? ids : nullptr);
        }
        done = true;
    });
    do {
        auto d = seat.lock()->decide(3, true, 17);
        assert(d.fire != d.knownCarrier);
    } while (!done);
    worker.join();
    manager.reset();
    assert(seat.expired());
}
