#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../windward/wind22/include/ai_pass_gate.h"
#include <cassert>
#include <future>
#include <thread>

int main() {
    using namespace std::chrono;
    AiPassGate gate;
    assert(gate.enter());
    auto secondWorker = std::async(std::launch::async, [&] {
        bool entered = gate.enter();
        if (entered) gate.leave();
        return entered;
    });
    assert(secondWorker.get());
    assert(!gate.pause(milliseconds(1)));
    assert(gate.enter());
    gate.leave();

    // The saver closes admission and waits for the original pass to finish.
    auto save = std::async(std::launch::async, [&] { return gate.pause(seconds(5)); });
    const auto deadline = steady_clock::now() + seconds(3);
    while (gate.enter()) {
        gate.leave();
        assert(steady_clock::now() < deadline);
        std::this_thread::yield();
    }
    assert(save.wait_for(milliseconds(0)) == std::future_status::timeout);
    gate.leave();
    assert(save.get());
    assert(!gate.enter());
    assert(!gate.pause(milliseconds(0)));
    gate.resume();
    for (int i = 0; i < 3; ++i) {
        assert(gate.enter());
        gate.leave();
        assert(gate.pause(milliseconds(0)));
        gate.resume();
    }
}
