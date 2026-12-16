#include "rawinput.hpp"
#include "input.hpp"
#include <atomic>
#include <mutex>
#include <tlhelp32.h>
#include <vector>

namespace {
using GetData = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
using GetBuffer = UINT(WINAPI*)(PRAWINPUT, PUINT, UINT);

std::atomic<uintptr_t> g_real_data{0}, g_real_buffer{0};
std::atomic<uint32_t> g_blocked{0}, g_passed{0};
std::atomic<bool> g_seen{false};
struct Patched {
    uintptr_t slot, old_value, new_value;
};
std::vector<Patched> g_patched;
std::mutex g_lock;

constexpr UINT kRidInput = 0x10000003;
constexpr uint16_t kReleases = 0x0002 | 0x0008 | 0x0020 | 0x0080 | 0x0200;

// Wipes a mouse packet while the menu has the mouse (x64 layout: type at 0, size at 4, RAWMOUSE from 24).
void silence(uint8_t* packet) {
    if (*reinterpret_cast<uint32_t*>(packet) != 0) return; // not the mouse
    bool moving = *reinterpret_cast<uint64_t*>(packet + 36) != 0;
    if (!input::capturing()) {
        if (moving) g_passed++;
        return;
    }
    if (moving) g_blocked++;
    *reinterpret_cast<uint16_t*>(packet + 28) &= kReleases; // only releases go through
    *reinterpret_cast<uint16_t*>(packet + 30) = 0;          // wheel
    *reinterpret_cast<uint32_t*>(packet + 32) = 0;
    *reinterpret_cast<uint64_t*>(packet + 36) = 0;          // x and y
    if (!g_seen.exchange(true)) log_line("souris bloquee par Raw Input");
}

UINT WINAPI data(HRAWINPUT input, UINT command, LPVOID out, PUINT size, UINT header) {
    auto real = reinterpret_cast<GetData>(g_real_data.load());
    UINT read = real(input, command, out, size, header);
    if (command == kRidInput && out && read != static_cast<UINT>(-1) && read >= 44) silence(static_cast<uint8_t*>(out));
    return read;
}

UINT WINAPI buffer(PRAWINPUT out, PUINT size, UINT header) {
    auto real = reinterpret_cast<GetBuffer>(g_real_buffer.load());
    UINT count = real(out, size, header);
    if (out && count != static_cast<UINT>(-1)) {
        auto* packet = reinterpret_cast<uint8_t*>(out);
        for (UINT i = 0; i < count; ++i) {
            uint32_t length = *reinterpret_cast<uint32_t*>(packet + 4);
            if (length >= 44) silence(packet);
            packet += (length + 7) & ~static_cast<uint32_t>(7);
        }
    }
    return count;
}

std::string narrow(const std::wstring& s) {
    std::string out;
    for (wchar_t c : s) out += c < 128 ? static_cast<char>(c) : '?';
    return out;
}

bool write_slot(uintptr_t slot, uintptr_t value) {
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(slot), 8, PAGE_READWRITE, &old)) return false;
    reinterpret_cast<std::atomic<uintptr_t>*>(slot)->store(value);
    VirtualProtect(reinterpret_cast<void*>(slot), 8, old, &old);
    return true;
}

void patch(const uint8_t* base, const std::pair<uintptr_t, uintptr_t> (&swaps)[2], std::vector<Patched>& done) {
    auto word = [&](size_t at) { return static_cast<size_t>(*reinterpret_cast<const uint32_t*>(base + at)); };
    size_t optional = word(0x3C) + 24;
    if (*reinterpret_cast<const uint16_t*>(base + optional) != 0x20B) return; // not a 64-bit module
    size_t descriptor = word(optional + 120);
    if (descriptor == 0) return;
    while (word(descriptor + 12) != 0) {
        auto* slot = reinterpret_cast<uintptr_t*>(const_cast<uint8_t*>(base) + word(descriptor + 16));
        while (*slot != 0) {
            for (auto& [old_value, new_value] : swaps)
                if (*slot == old_value && write_slot(reinterpret_cast<uintptr_t>(slot), new_value))
                    done.push_back({reinterpret_cast<uintptr_t>(slot), old_value, new_value});
            ++slot;
        }
        descriptor += 20;
    }
}
// ---- the game's window: the surest way to hold back the mouse ---------------------------------------------------
// Whatever the game reads the mouse with, it first arrives in its window as WM_INPUT. While a menu has the mouse,
// the window's procedure drops those messages (and the mouse messages) before the game sees them.
HWND g_window = nullptr;
WNDPROC g_old_proc = nullptr;
std::atomic<uint32_t> g_dropped{0};

LRESULT CALLBACK game_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    bool mouse_held = input::capturing();
    if (message == WM_INPUT && (mouse_held || input::panel_open_for_keys())) {
        alignas(8) uint8_t buffer[128];
        UINT size = sizeof buffer;
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), kRidInput, buffer, &size, sizeof(RAWINPUTHEADER)) != static_cast<UINT>(-1)) {
            auto* raw = reinterpret_cast<RAWINPUT*>(buffer);
            bool drop = false;
            if (raw->header.dwType == RIM_TYPEMOUSE && mouse_held) {
                // Releases still go through: a button the game saw pressed must be let go.
                drop = (raw->data.mouse.usButtonFlags & kReleases) == 0;
            } else if (raw->header.dwType == RIM_TYPEKEYBOARD && input::panel_open_for_keys()) {
                drop = !(raw->data.keyboard.Flags & RI_KEY_BREAK);
            }
            if (drop) {
                g_dropped++;
                if (raw->header.dwType == RIM_TYPEMOUSE) g_blocked++;
                return DefWindowProcW(window, message, wp, lp);  // frees the packet
            }
        }
    }
    if (mouse_held && ((message >= WM_MOUSEMOVE && message <= WM_MBUTTONDBLCLK && message != WM_LBUTTONUP && message != WM_RBUTTONUP &&
                        message != WM_MBUTTONUP) || message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL))
        return 0;
    return CallWindowProcW(g_old_proc, window, message, wp, lp);
}

struct Search {
    HWND best = nullptr;
    long area = 0;
};

BOOL CALLBACK find_window(HWND window, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(window)) return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(window, cls, 64);
    if (wcsstr(cls, L"VIContextMenu") || wcsstr(cls, L"ConsoleWindowClass")) return TRUE;
    RECT r{};
    GetClientRect(window, &r);
    long area = (r.right - r.left) * (r.bottom - r.top);
    auto* s = reinterpret_cast<Search*>(lp);
    if (area > s->area) {
        s->area = area;
        s->best = window;
    }
    return TRUE;
}

void subclass_game_window() {
    Search s;
    EnumWindows(find_window, reinterpret_cast<LPARAM>(&s));
    if (!s.best) {
        log_line("fenetre du jeu introuvable");
        return;
    }
    g_window = s.best;
    g_old_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(game_proc)));
    log_line(g_old_proc ? "fenetre du jeu surveillee (WM_INPUT)" : "fenetre du jeu : sous-classement refuse");
}

void unsubclass_game_window() {
    if (g_window && g_old_proc && reinterpret_cast<WNDPROC>(GetWindowLongPtrW(g_window, GWLP_WNDPROC)) == game_proc)
        SetWindowLongPtrW(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_old_proc));
    g_window = nullptr;
}
}  // namespace

namespace rawinput {
void install() {
    subclass_game_window();
    HMODULE user = GetModuleHandleA("user32.dll");
    g_real_data = reinterpret_cast<uintptr_t>(GetProcAddress(user, "GetRawInputData"));
    g_real_buffer = reinterpret_cast<uintptr_t>(GetProcAddress(user, "GetRawInputBuffer"));
    std::pair<uintptr_t, uintptr_t> swaps[2] = {
        {g_real_data, reinterpret_cast<uintptr_t>(&data)},
        {g_real_buffer, reinterpret_cast<uintptr_t>(&buffer)},
    };
    wchar_t windows_dir[MAX_PATH]{};
    GetWindowsDirectoryW(windows_dir, MAX_PATH);
    std::wstring windows = windows_dir;
    for (auto& c : windows) c = static_cast<wchar_t>(towlower(c));

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return;
    std::lock_guard g(g_lock);
    MODULEENTRY32W module{sizeof(module)};
    for (BOOL more = Module32FirstW(snapshot, &module); more; more = Module32NextW(snapshot, &module)) {
        std::wstring path = module.szExePath;
        for (auto& c : path) c = static_cast<wchar_t>(towlower(c));
        if (path.rfind(windows, 0) == 0) continue; // Windows' own modules stay as they are
        size_t before = g_patched.size();
        patch(module.modBaseAddr, swaps, g_patched);
        if (g_patched.size() > before) log_line("lecture souris interceptee : " + narrow(path));
    }
    CloseHandle(snapshot);
    if (g_patched.empty()) log_line("aucune lecture de souris dans les modules (la fenetre du jeu est surveillee)");
}

void remove() {
    unsubclass_game_window();
    std::lock_guard g(g_lock);
    for (auto& p : g_patched)
        if (reinterpret_cast<std::atomic<uintptr_t>*>(p.slot)->load() == p.new_value) write_slot(p.slot, p.old_value);
    g_patched.clear();
}

uint32_t blocked() { return g_blocked; }
uint32_t passed() { return g_passed; }
}  // namespace rawinput
