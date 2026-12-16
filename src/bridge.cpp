#include "bridge.hpp"
#include <chrono>
#include <deque>
#include <mutex>

static std::mutex g_lock;
static Snapshot g_snapshot;
static std::deque<bridge::Action> g_actions;
static std::deque<bridge::Toast> g_toasts;

double bridge::now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

Snapshot bridge::snapshot() {
    std::lock_guard g(g_lock);
    return g_snapshot;
}

void bridge::publish(const Snapshot& s) {
    std::lock_guard g(g_lock);
    g_snapshot = s;
}

void bridge::post(Action action) {
    std::lock_guard g(g_lock);
    if (g_actions.size() < 256) g_actions.push_back(std::move(action));
}

void bridge::run_actions(const ViceHook& hook) {
    std::deque<Action> todo;
    {
        std::lock_guard g(g_lock);
        todo.swap(g_actions);
    }
    for (auto& action : todo) action(hook);
}

void bridge::say(const std::string& text) {
    std::lock_guard g(g_lock);
    g_toasts.push_back({text, now()});
    if (g_toasts.size() > 4) g_toasts.pop_front();
}

std::vector<bridge::Toast> bridge::toasts() {
    std::lock_guard g(g_lock);
    double t = now();
    while (!g_toasts.empty() && t - g_toasts.front().born > 3.0) g_toasts.pop_front();
    return {g_toasts.begin(), g_toasts.end()};
}
