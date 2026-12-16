#include "bridge.hpp"
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>

static std::mutex g_lock;
static Snapshot g_snapshot;
static std::deque<bridge::Action> g_actions;
static std::vector<bridge::Task> g_tasks;
static std::deque<bridge::Toast> g_toasts;
static bridge::Info g_info;
static bool g_card = false;
static Target g_card_target;
static std::atomic<bool> g_panel_request{false};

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

void bridge::later(Task task) {
    std::lock_guard g(g_lock);
    g_tasks.push_back(std::move(task));
}

void bridge::run_tasks(const ViceHook& hook) {
    std::vector<Task> todo;
    {
        std::lock_guard g(g_lock);
        todo.swap(g_tasks);
    }
    std::vector<Task> keep;
    for (auto& task : todo)
        if (!task(hook)) keep.push_back(std::move(task));
    std::lock_guard g(g_lock);
    for (auto& task : keep) g_tasks.push_back(std::move(task));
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

void bridge::set_info(Info info) {
    std::lock_guard g(g_lock);
    g_info = std::move(info);
}

bridge::Info bridge::info() {
    std::lock_guard g(g_lock);
    return g_info;
}

void bridge::set_card(bool open, const Target& target) {
    std::lock_guard g(g_lock);
    g_card = open;
    if (open) g_card_target = target;
}

bool bridge::card_open(Target* target) {
    std::lock_guard g(g_lock);
    if (g_card && target) *target = g_card_target;
    return g_card;
}

static bridge::Needs g_needs;
static std::atomic<bool> g_eject{false};
void bridge::set_needs(const Needs& needs) {
    std::lock_guard g(g_lock);
    g_needs = needs;
}
bridge::Needs bridge::needs() {
    std::lock_guard g(g_lock);
    return g_needs;
}
void bridge::request_eject() { g_eject = true; }
bool bridge::eject_requested() { return g_eject; }

void bridge::request_panel() { g_panel_request = true; }
bool bridge::take_panel_request() { return g_panel_request.exchange(false); }
