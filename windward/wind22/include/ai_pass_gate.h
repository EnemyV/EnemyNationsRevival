#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>

// Workers hold a count only while managing a player. They can run concurrently.
class AiPassGate {
public:
    bool enter() {
        std::lock_guard<std::mutex> lock(mutex);
        if (saving) return false;
        ++active;
        return true;
    }
    void leave() {
        std::lock_guard<std::mutex> lock(mutex);
        if (--active == 0) idle.notify_all();
    }
    bool pause(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex);
        if (saving) return false;
        saving = true;
        if (idle.wait_for(lock, timeout, [this] { return active == 0; })) return true;
        saving = false;
        return false;
    }
    void resume() {
        std::lock_guard<std::mutex> lock(mutex);
        saving = false;
    }
private:
    std::mutex mutex;
    std::condition_variable idle;
    unsigned active = 0;
    bool saving = false;
};
