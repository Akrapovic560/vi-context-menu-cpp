// The launcher: a small animated window (Dear ImGui) that injects the menu into the game, ejects it, installs it and
// updates it from the GitHub releases. Nothing else is needed next to it but the menu's DLL, which it fetches itself.
#include "common.hpp"
#include "imgui.h"
#include "fonts.hpp"
#include "imgui_impl_dx11.h"
#include "widgets.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi1_2.h>
#include <filesystem>
#include <mutex>
#include <thread>
#include <tlhelp32.h>
#include <wrl/client.h>

#ifndef VI_VERSION
#define VI_VERSION "0.0.0"
#endif

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace {
constexpr const char* kRepo = "Akrapovic560/vi-context-menu-cpp";
constexpr const wchar_t* kDll = L"vi_context_menu.dll";
constexpr const wchar_t* kLauncher = L"VIContextMenuLauncher.exe";
constexpr const char* kVersion = VI_VERSION;
constexpr float kWidth = 560, kHeight = 452;

// ---- what the launcher knows and says -------------------------------------------------------------------

enum class News { Checking, UpToDate, Available, Unknown };

struct Shared {
    std::mutex lock;
    std::string message = "Waiting for the game...";
    double message_at = 0;
    News news = News::Checking;
    std::string latest_tag;
    // The game, seen every half second.
    DWORD pid = 0;
    bool hooked = false, injected = false, installed = false;
    // Settings.
    std::atomic<bool> auto_inject{true};
    std::atomic<bool> busy{false};
    std::atomic<bool> restart{false};
    bool waiting = true;  // inject by itself when the game shows up
} S;

double now() {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / static_cast<double>(f.QuadPart);
}

void say(const std::string& text) {
    std::lock_guard g(S.lock);
    S.message = text;
    S.message_at = now();
    log_line("launcher: " + text);
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string narrow(const std::wstring& s) { return std::string(s.begin(), s.end()); }

std::vector<int> numbers(std::string v) {
    if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
    std::vector<int> out;
    size_t at = 0;
    while (at <= v.size()) {
        size_t dot = v.find('.', at);
        if (dot == std::string::npos) dot = v.size();
        out.push_back(atoi(v.substr(at, dot - at).c_str()));
        at = dot + 1;
    }
    return out;
}

bool newer(const std::string& a, const std::string& b) { return numbers(a) > numbers(b); }

// ---- the game -------------------------------------------------------------------------------------------

DWORD game_pid() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W e{sizeof(e)};
    DWORD found = 0;
    for (BOOL more = Process32FirstW(snap, &e); more && !found; more = Process32NextW(snap, &e))
        if (_wcsicmp(e.szExeFile, L"vodka.exe") == 0) found = e.th32ProcessID;
    CloseHandle(snap);
    return found;
}

// The DLL only works once ViceHook is in the game, which takes a moment after the game starts.
bool has_vicehook(DWORD pid) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W e{sizeof(e)};
    bool found = false;
    for (BOOL more = Module32FirstW(snap, &e); more && !found; more = Module32NextW(snap, &e))
        found = _wcsicmp(e.szModule, L"ViceHook.dll") == 0;
    CloseHandle(snap);
    return found;
}

std::wstring eject_event(DWORD pid) {
    wchar_t name[96];
    swprintf(name, 96, L"Local\\%S_Eject_%lu", product::kId, pid);
    return name;
}

// The DLL is running as long as its eject event exists.
bool is_active(DWORD pid) {
    HANDLE h = OpenEventW(EVENT_MODIFY_STATE, FALSE, eject_event(pid).c_str());
    if (!h) return false;
    CloseHandle(h);
    return true;
}

template <class F>
bool wait_until(F state) {
    for (int i = 0; i < 100; ++i) {
        if (state()) return true;
        Sleep(100);
    }
    return false;
}

fs::path my_folder() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return fs::path(path).parent_path();
}

bool installed() { return fs::is_regular_file(my_folder() / kDll); }

// Returns an error text, or empty on success.
std::string inject(DWORD pid) {
    if (is_active(pid)) return {};
    if (!has_vicehook(pid)) return "ViceHook is not loaded in the game (yet)";
    fs::path dll = my_folder() / kDll;
    if (!fs::is_regular_file(dll)) return "the menu file must be next to the launcher";
    // A copy is injected, so the original can be updated while the game runs.
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    fs::path copy = fs::path(temp) / (std::wstring(widen(std::string(product::kId))) + L"_" + std::to_wstring(GetTickCount64()) + L".dll");
    std::error_code ec;
    fs::copy_file(dll, copy, fs::copy_options::overwrite_existing, ec);
    if (ec) return ec.message();
    std::wstring path = copy.wstring();
    size_t bytes = (path.size() + 1) * sizeof(wchar_t);
    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
                                 FALSE, pid);
    if (!process) return "access to the game denied (try as administrator)";
    bool ok = false;
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (remote && WriteProcessMemory(process, remote, path.c_str(), bytes, nullptr)) {
        auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
        HANDLE thread = CreateRemoteThread(process, nullptr, 0, load, remote, 0, nullptr);
        if (thread) {
            ok = WaitForSingleObject(thread, 15000) == WAIT_OBJECT_0;
            if (ok) VirtualFreeEx(process, remote, 0, MEM_RELEASE);
            CloseHandle(thread);
        }
    }
    CloseHandle(process);
    if (ok && wait_until([&] { return is_active(pid); })) return {};
    return "injection failed";
}

std::string eject(DWORD pid) {
    HANDLE h = OpenEventW(EVENT_MODIFY_STATE, FALSE, eject_event(pid).c_str());
    if (!h) return "not injected";
    SetEvent(h);
    CloseHandle(h);
    return wait_until([&] { return !is_active(pid); }) ? std::string() : "the game did not answer";
}

// ---- releases -------------------------------------------------------------------------------------------

// Runs a Windows tool without a console window and returns what it printed. False if it failed.
bool tool(const std::wstring& command_line, std::string* out) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &sa, 0)) return false;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof(si)};
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = write;
    si.hStdError = write;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = command_line;
    bool started = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(write);
    if (!started) {
        CloseHandle(read);
        return false;
    }
    std::string text;
    char buffer[4096];
    DWORD got;
    while (ReadFile(read, buffer, sizeof buffer, &got, nullptr) && got) text.append(buffer, got);
    WaitForSingleObject(pi.hProcess, 60000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(read);
    if (out) *out = text;
    return code == 0;
}

std::wstring system_tool(const wchar_t* name) {
    wchar_t dir[MAX_PATH];
    GetSystemDirectoryW(dir, MAX_PATH);
    return std::wstring(L"\"") + dir + L"\\" + name + L"\"";
}

// Tag of the latest release, for example "v0.2.0". Empty and an error when there is none or no internet.
std::string latest(std::string* error) {
    std::string json;
    std::wstring url = L"https://api.github.com/repos/" + widen(kRepo) + L"/releases/latest";
    if (!tool(system_tool(L"curl.exe") + L" -sSfL -H \"User-Agent: launcher\" \"" + url + L"\"", &json)) {
        *error = "no internet, or no release published yet";
        return {};
    }
    size_t at = json.find("\"tag_name\"");
    if (at == std::string::npos) {
        *error = "unexpected answer from GitHub";
        return {};
    }
    size_t a = json.find('"', json.find(':', at) + 1), b = a == std::string::npos ? a : json.find('"', a + 1);
    if (b == std::string::npos) {
        *error = "unexpected answer from GitHub";
        return {};
    }
    std::string tag = json.substr(a + 1, b - a - 1);
    bool valid = !tag.empty();
    for (char c : tag) valid = valid && (isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-');
    if (!valid) {
        *error = "unexpected version name";
        return {};
    }
    return tag;
}

bool sha256(const fs::path& file, std::string* hash) {
    std::string out;
    if (!tool(system_tool(L"certutil.exe") + L" -hashfile \"" + file.wstring() + L"\" SHA256", &out)) return false;
    size_t first = out.find('\n');
    if (first == std::string::npos) return false;
    size_t second = out.find('\n', first + 1);
    std::string line = out.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
    hash->clear();
    for (char c : line)
        if (isxdigit(static_cast<unsigned char>(c))) hash->push_back(static_cast<char>(tolower(c)));
    return hash->size() == 64;
}

// Downloads the files of a release as <name>.new, checking each against SHA256SUMS. Empty on success.
std::string download(const std::string& tag, const fs::path& into) {
    std::wstring base = L"https://github.com/" + widen(kRepo) + L"/releases/download/" + widen(tag);
    std::string sums;
    if (!tool(system_tool(L"curl.exe") + L" -sSfL \"" + base + L"/SHA256SUMS\"", &sums)) return "cannot download the checksums";
    for (const wchar_t* name : {kDll, kLauncher}) {
        fs::path target = into / (std::wstring(name) + L".new");
        if (!tool(system_tool(L"curl.exe") + L" -sSfL -o \"" + target.wstring() + L"\" \"" + base + L"/" + name + L"\"", nullptr))
            return "cannot download " + narrow(name);
        std::string expected, line;
        std::string wanted = narrow(name);
        size_t pos = 0;
        while (pos < sums.size()) {
            size_t end = sums.find('\n', pos);
            line = sums.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = end == std::string::npos ? sums.size() : end + 1;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            size_t sep = line.find("  ");
            if (sep != std::string::npos && line.substr(sep + 2) == wanted) {
                expected = line.substr(0, sep);
                for (char& c : expected) c = static_cast<char>(tolower(c));
            }
        }
        std::string actual;
        if (expected.empty()) return "checksum missing";
        if (!sha256(target, &actual) || actual != expected) {
            std::error_code ec;
            fs::remove(target, ec);
            return wanted + ": checksum does not match, update cancelled";
        }
    }
    return {};
}

// A running program cannot be overwritten, but it can be renamed.
bool replace_file(const fs::path& folder, const wchar_t* name, std::string* error) {
    fs::path current = folder / name, old = folder / (std::wstring(name) + L".old"), fresh = folder / (std::wstring(name) + L".new");
    std::error_code ec;
    fs::remove(old, ec);
    if (fs::exists(current)) {
        fs::rename(current, old, ec);
        if (ec) {
            *error = ec.message();
            return false;
        }
    }
    fs::rename(fresh, current, ec);
    if (ec) *error = ec.message();
    return !ec;
}

std::string update() {
    say("Checking for updates...");
    std::string error, tag = latest(&error);
    {
        std::lock_guard g(S.lock);
        S.news = tag.empty() ? News::Unknown : newer(tag, kVersion) ? News::Available : News::UpToDate;
        S.latest_tag = tag;
    }
    if (tag.empty()) return error;
    if (!newer(tag, kVersion)) return std::string("Already up to date (v") + kVersion + ").";
    say("Downloading " + tag + "...");
    fs::path folder = my_folder();
    std::string failure = download(tag, folder);
    if (!failure.empty()) return failure;
    DWORD pid = game_pid();
    bool was_active = pid && is_active(pid);
    if (was_active) {
        failure = eject(pid);
        if (!failure.empty()) return failure;
    }
    for (const wchar_t* name : {kDll, kLauncher})
        if (!replace_file(folder, name, &failure)) return failure;
    if (was_active) {
        failure = inject(pid);
        if (!failure.empty()) return failure;
    }
    S.restart = true;
    return "Updated to " + tag + ". Restarting...";
}

// The launcher alone is enough: it fetches the menu from the latest release.
std::string install() {
    say("Downloading the menu...");
    std::string error, tag = latest(&error);
    if (tag.empty()) return error;
    fs::path folder = my_folder();
    std::string failure = download(tag, folder);
    if (!failure.empty()) return failure;
    for (const wchar_t* name : {kDll, kLauncher}) {
        // The launcher itself is only replaced by a newer one.
        if (std::wstring(name) == kLauncher && !newer(tag, kVersion)) {
            std::error_code ec;
            fs::remove(folder / (std::wstring(name) + L".new"), ec);
            continue;
        }
        if (!replace_file(folder, name, &failure)) return failure;
        if (std::wstring(name) == kLauncher) S.restart = true;
    }
    return "Installed " + tag + ".";
}

enum class Command { Inject, Eject, Update };

// Runs a button without freezing the window.
void start(Command command) {
    if (S.busy.exchange(true)) return;
    std::thread([command] {
        std::string result;
        DWORD pid = game_pid();
        if ((command == Command::Inject || command == Command::Update) && !installed()) {
            result = install();
        } else if (command == Command::Update) {
            result = update();
        } else if (!pid) {
            result = "the game is not running";
        } else if (command == Command::Inject) {
            result = inject(pid);
            if (result.empty()) result = "Injected. Hold Ctrl and right-click in the game.";
        } else {
            result = eject(pid);
            if (result.empty()) result = "Ejected.";
        }
        bool failed = result.rfind("the ", 0) == 0 || result.find("fail") != std::string::npos || result.find("cannot") != std::string::npos ||
                      result.find("denied") != std::string::npos || result.find("no internet") != std::string::npos;
        say(failed ? "Error: " + result : result);
        S.busy = false;
    }).detach();
}

// Watches the game twice a second; injects by itself when it shows up.
void watch() {
    for (;;) {
        DWORD pid = game_pid();
        bool hooked = pid && has_vicehook(pid), active = pid && is_active(pid), have = installed();
        bool start_inject = false;
        {
            std::lock_guard g(S.lock);
            if (!pid && !S.waiting) {
                S.waiting = true;
                S.message = "Waiting for the game...";
                S.message_at = now();
            }
            S.pid = pid;
            S.hooked = hooked;
            S.injected = active;
            S.installed = have;
            if (have && hooked && !active && S.waiting && S.auto_inject && !S.busy) {
                S.waiting = false;
                start_inject = true;
            }
        }
        if (start_inject) start(Command::Inject);
        Sleep(500);
    }
}

// Checked at start, then every half hour: the window may stay open for long.
void check_updates() {
    for (;;) {
        std::string error, tag = latest(&error);
        {
            std::lock_guard g(S.lock);
            S.news = tag.empty() ? News::Unknown : newer(tag, kVersion) ? News::Available : News::UpToDate;
            S.latest_tag = tag;
        }
        for (int i = 0; i < 1800; ++i) Sleep(1000);
    }
}

// ---- the window -----------------------------------------------------------------------------------------

struct Window {
    HWND hwnd = nullptr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<ID3D11RenderTargetView> view;
    float dpi = 1.0f;
    int width = 0, height = 0;
    bool hand = false;
    bool closing = false;
    double started = 0;
} W;

ImVec4 rgb(float r, float g, float b, float a = 1.0f) { return ImVec4(r, g, b, a); }

LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ImGuiIO* io = ImGui::GetCurrentContext() ? &ImGui::GetIO() : nullptr;
    switch (msg) {
    case WM_NCHITTEST: {
        POINT p{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
        ScreenToClient(hwnd, &p);
        // The title bar drags the window; the two buttons on its right stay clickable.
        if (p.y < static_cast<int>(54 * W.dpi) && p.x < W.width - static_cast<int>(104 * W.dpi)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, W.hand ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (io) io->AddMousePosEvent(static_cast<float>(static_cast<short>(LOWORD(lp))), static_cast<float>(static_cast<short>(HIWORD(lp))));
        {
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&t);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (io) io->AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetCapture(hwnd);
        if (io) io->AddMouseButtonEvent(0, true);
        return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        if (io) io->AddMouseButtonEvent(0, false);
        return 0;
    case WM_MOUSEWHEEL:
        if (io) io->AddMouseWheelEvent(0, static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool make_target() {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(W.swap->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
    return SUCCEEDED(W.device->CreateRenderTargetView(back.Get(), nullptr, &W.view));
}

bool create_window() {
    SetProcessDPIAware();
    HDC dc = GetDC(nullptr);
    W.dpi = GetDeviceCaps(dc, LOGPIXELSX) / 96.0f;
    ReleaseDC(nullptr, dc);
    W.width = static_cast<int>(kWidth * W.dpi);
    W.height = static_cast<int>(kHeight * W.dpi);

    WNDCLASSEXW cls{sizeof(cls)};
    cls.style = CS_DBLCLKS;
    cls.lpfnWndProc = proc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"VIContextMenuLauncher";
    cls.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&cls);
    int x = (GetSystemMetrics(SM_CXSCREEN) - W.width) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - W.height) / 2;
    std::wstring title = std::wstring(product::kName) + L" Launcher";
    W.hwnd = CreateWindowExW(WS_EX_APPWINDOW, cls.lpszClassName, title.c_str(), WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, x, y, W.width, W.height,
                             nullptr, nullptr, cls.hInstance, nullptr);
    if (!W.hwnd) return false;
    // Round corners on Windows 11, dark frame everywhere.
    int round = 2, dark = 1;
    DwmSetWindowAttribute(W.hwnd, 33, &round, sizeof round);
    DwmSetWindowAttribute(W.hwnd, 20, &dark, sizeof dark);

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1};
    D3D_FEATURE_LEVEL got;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &W.device, &got, &W.context);
    if (FAILED(hr))
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &W.device, &got, &W.context);
    if (FAILED(hr)) return false;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(W.device.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = W.width;
    desc.Height = W.height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    if (FAILED(factory->CreateSwapChainForHwnd(W.device.Get(), W.hwnd, &desc, nullptr, nullptr, &W.swap))) return false;
    factory->MakeWindowAssociation(W.hwnd, DXGI_MWA_NO_ALT_ENTER);
    return make_target();
}

ImFont* g_big = nullptr;

void load_fonts() {
    ImFont* body = nullptr;
    fonts::load(17.0f * W.dpi, &body, &g_big);
}

float ease(float t) { return t * t * (3.0f - 2.0f * t); }

// ---- the pieces of the screen ---------------------------------------------------------------------------

// Rounded card with a thin edge.
void card(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha, ImVec4 edge = rgb(1, 1, 1, 0.07f)) {
    dl->AddRectFilled(a, b, w::U32(rgb(0.085f, 0.098f, 0.125f, 1), alpha), w::S(16));
    dl->AddRect(a, b, w::U32(edge, alpha), w::S(16), 0, w::S(1.2f));
}

void text(ImDrawList* dl, ImVec2 at, ImVec4 color, const char* s, float alpha = 1.0f) { dl->AddText(at, w::U32(color, alpha), s); }

// A button of the launcher: dims and stops answering when it cannot be used.
bool action(const char* label, ImVec2 pos, ImVec2 size, bool usable, bool primary, float alpha) {
    ImGui::SetCursorScreenPos(pos);
    ImGuiID id = ImGui::GetID(label);
    ImGui::InvisibleButton(label, size);
    bool hovered = usable && ImGui::IsItemHovered(), held = usable && ImGui::IsItemActive();
    bool pressed = usable && ImGui::IsItemDeactivated() && ImGui::IsItemHovered();
    if (hovered) W.hand = true;
    float hot = w::Anim(id + 1, hovered ? 1.0f : 0.0f, 20.0f), press = w::Anim(id + 2, held ? 1.0f : 0.0f, 32.0f), on = w::Anim(id + 3, usable ? 1.0f : 0.0f, 14.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float shrink = w::S(2) * press;
    ImVec2 a(pos.x + shrink, pos.y + shrink), b(pos.x + size.x - shrink, pos.y + size.y - shrink);
    float round = w::S(12), k = alpha * (0.38f + 0.62f * on);
    ImVec2 ts = ImGui::CalcTextSize(label);
    ImVec2 at((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f - w::S(0.5f));
    if (primary) {
        if (hot > 0.01f) dl->AddRectFilled(ImVec2(a.x - w::S(3), a.y - w::S(3)), ImVec2(b.x + w::S(3), b.y + w::S(3)), w::U32(w::accent, 0.16f * hot * k), round + w::S(3));
        dl->AddRectFilled(a, b, w::U32(w::mix(w::accent, rgb(1, 1, 1), 0.14f * hot), k), round);
        text(dl, at, rgb(0.04f, 0.06f, 0.07f), label, k);
    } else {
        dl->AddRectFilled(a, b, w::U32(w::mix(rgb(1, 1, 1, 0.07f), rgb(1, 1, 1, 0.14f), hot), k), round);
        if (hot > 0.01f) dl->AddRect(a, b, w::U32(w::accent, 0.55f * hot), round, 0, w::S(1.2f));
        text(dl, at, w::mix(rgb(0.58f, 0.62f, 0.68f), rgb(0.93f, 0.94f, 0.96f), 0.6f + 0.4f * hot), label, k);
    }
    return pressed;
}

// The little buttons of the title bar.
bool caption(const char* id, ImVec2 pos, bool close, float alpha) {
    ImVec2 size(w::S(44), w::S(30));
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton(id, size);
    bool hovered = ImGui::IsItemHovered();
    if (hovered) W.hand = true;
    float hot = w::Anim(ImGui::GetID(id), hovered ? 1.0f : 0.0f, 22.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec4 bg = close ? rgb(0.88f, 0.25f, 0.27f, 1) : rgb(1, 1, 1, 0.12f);
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), w::U32(bg, hot * alpha), w::S(8));
    ImVec2 c(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
    ImU32 line = w::U32(w::mix(rgb(0.62f, 0.66f, 0.72f), rgb(1, 1, 1), hot), alpha);
    float r = w::S(5);
    if (close) {
        dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), line, w::S(1.4f));
        dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), line, w::S(1.4f));
    } else {
        dl->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x + r, c.y), line, w::S(1.4f));
    }
    return ImGui::IsItemDeactivated() && hovered;
}

// One line of the "state" card: a dot that is green, amber or grey, and a word.
void state_line(ImDrawList* dl, ImVec2 at, const char* label, const char* value, int level, float alpha) {
    static const ImVec4 colors[] = {rgb(0.45f, 0.48f, 0.54f), rgb(0.96f, 0.72f, 0.28f), rgb(0.30f, 0.86f, 0.52f)};
    dl->AddCircleFilled(ImVec2(at.x + w::S(5), at.y + w::S(11)), w::S(4), w::U32(colors[level], alpha), 16);
    text(dl, ImVec2(at.x + w::S(18), at.y), rgb(0.58f, 0.62f, 0.68f), label, alpha);
    ImVec2 ts = ImGui::CalcTextSize(value);
    text(dl, ImVec2(at.x + w::S(168) - ts.x, at.y), rgb(0.92f, 0.93f, 0.95f), value, alpha);
}

void draw(const ImVec2 size) {
    double t = now() - W.started;
    float intro = ease(std::clamp(static_cast<float>(t) / 0.55f, 0.0f, 1.0f));
    // Each card comes in a little after the previous one, sliding up.
    auto enter = [&](float delay) {
        float v = ease(std::clamp((static_cast<float>(t) - delay) / 0.45f, 0.0f, 1.0f));
        return v;
    };

    std::string message, latest_tag;
    double message_at;
    News news;
    DWORD pid;
    bool hooked, injected, have;
    {
        std::lock_guard g(S.lock);
        message = S.message;
        message_at = S.message_at;
        news = S.news;
        latest_tag = S.latest_tag;
        pid = S.pid;
        hooked = S.hooked;
        injected = S.injected;
        have = S.installed;
    }
    bool busy = S.busy;

    // The accent follows the state: teal when ready, amber when an update waits.
    ImVec4 want = news == News::Available ? rgb(0.98f, 0.74f, 0.30f) : injected ? rgb(0.30f, 0.86f, 0.52f) : rgb(0.31f, 0.82f, 0.77f);
    float k = 1.0f - std::exp(-6.0f * ImGui::GetIO().DeltaTime);
    w::accent = w::mix(w::accent, want, k);

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, rgb(0.043f, 0.051f, 0.067f, 1));
    ImGui::Begin("##launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float margin = w::S(28);

    // A soft glow in the corner, in the colour of the moment.
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, w::S(190)), w::U32(w::accent, 0.10f * intro), w::U32(w::accent, 0.10f * intro),
                                w::U32(w::accent, 0.0f), w::U32(w::accent, 0.0f));
    dl->AddRect(ImVec2(0, 0), size, w::U32(rgb(1, 1, 1, 0.08f)), 0, 0, w::S(1.5f));

    // ---- title bar
    float a = enter(0.0f);
    ImVec2 logo(margin + w::S(9), w::S(28));
    float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(t) * 2.2f);
    dl->AddCircleFilled(logo, w::S(11) + w::S(1.5f) * pulse, w::U32(w::accent, 0.16f * a), 32);
    dl->AddCircleFilled(logo, w::S(7), w::U32(w::accent, a), 24);
    ImGui::PushFont(g_big);
    text(dl, ImVec2(margin + w::S(28), w::S(14)), rgb(0.94f, 0.95f, 0.97f), "VI Context Menu", a);
    float tw = ImGui::CalcTextSize("VI Context Menu").x;
    ImGui::PopFont();
    char chip[32];
    snprintf(chip, sizeof chip, "v%s", kVersion);
    ImVec2 cs = ImGui::CalcTextSize(chip);
    ImVec2 c0(margin + w::S(28) + tw + w::S(12), w::S(19)), c1(c0.x + cs.x + w::S(16), c0.y + cs.y + w::S(6));
    dl->AddRectFilled(c0, c1, w::U32(w::accent, 0.14f * a), w::S(10));
    text(dl, ImVec2(c0.x + w::S(8), c0.y + w::S(3)), w::accent, chip, a);
    if (caption("min", ImVec2(size.x - w::S(100), w::S(13)), false, a)) ShowWindow(W.hwnd, SW_MINIMIZE);
    if (caption("close", ImVec2(size.x - w::S(52), w::S(13)), true, a)) W.closing = true;

    // ---- the state of the game and of the menu
    {
        float e = enter(0.08f), slide = (1 - e) * w::S(14);
        ImVec2 p0(margin, w::S(66) + slide), p1(size.x - margin, w::S(214) + slide);
        card(dl, p0, p1, e);
        const char* title;
        const char* sub;
        int dot;  // 0 grey, 1 amber, 2 green
        if (!have) { title = "Menu not installed"; sub = "Click Install: it is downloaded from the latest release."; dot = 1; }
        else if (!pid) { title = "Waiting for the game"; sub = "Start the game: the menu is injected by itself."; dot = 0; }
        else if (injected) { title = "Menu injected"; sub = "Hold Ctrl and right-click in the game. F2 opens the settings."; dot = 2; }
        else if (!hooked) { title = "Game found"; sub = "Waiting for ViceHook to load in the game..."; dot = 1; }
        else { title = "Ready to inject"; sub = "Click Inject, or let the launcher do it."; dot = 1; }
        // The big title swaps with a short fade: the text of the previous state eases out.
        static std::string shown;
        static double changed = 0;
        if (shown != title) {
            shown = title;
            changed = t;
        }
        float swap = ease(std::clamp(static_cast<float>(t - changed) / 0.3f, 0.0f, 1.0f));
        ImVec4 dot_color = dot == 2 ? rgb(0.30f, 0.86f, 0.52f) : dot == 1 ? rgb(0.96f, 0.72f, 0.28f) : rgb(0.45f, 0.48f, 0.54f);
        static ImVec4 dot_now = dot_color;
        dot_now = w::mix(dot_now, dot_color, 1.0f - std::exp(-9.0f * ImGui::GetIO().DeltaTime));
        ImVec2 c(p0.x + w::S(40), p0.y + w::S(46));
        float ring = std::fmod(static_cast<float>(t) * 0.9f, 1.0f);
        if (dot != 0 || busy) {
            dl->AddCircle(c, w::S(13) + w::S(16) * ring, w::U32(dot_now, 0.5f * (1 - ring) * e), 40, w::S(2));
        }
        dl->AddCircleFilled(c, w::S(15), w::U32(dot_now, 0.16f * e), 32);
        dl->AddCircleFilled(c, w::S(8.5f), w::U32(dot_now, e), 32);
        ImGui::PushFont(g_big);
        text(dl, ImVec2(p0.x + w::S(70), p0.y + w::S(24) + (1 - swap) * w::S(6)), rgb(0.95f, 0.96f, 0.98f), title, e * swap);
        ImGui::PopFont();
        text(dl, ImVec2(p0.x + w::S(70), p0.y + w::S(54)), rgb(0.60f, 0.64f, 0.70f), sub, e * swap);

        // The two small states under it.
        float y = p0.y + w::S(94);
        state_line(dl, ImVec2(p0.x + w::S(24), y), "Game", pid ? "running" : "not running", pid ? 2 : 0, e);
        state_line(dl, ImVec2(p0.x + w::S(24), y + w::S(26)), "ViceHook", hooked ? "loaded" : "not loaded", hooked ? 2 : pid ? 1 : 0, e);
        state_line(dl, ImVec2(p0.x + w::S(262), y), "Menu file", have ? "installed" : "missing", have ? 2 : 1, e);
        state_line(dl, ImVec2(p0.x + w::S(262), y + w::S(26)), "Injected", injected ? "yes" : "no", injected ? 2 : 0, e);
        // Work in progress: a light slides along the bottom edge of the card.
        if (busy) {
            float x = std::fmod(static_cast<float>(t) * 0.9f, 1.4f) - 0.2f;
            float width = p1.x - p0.x;
            float s0 = std::clamp(x, 0.0f, 1.0f), s1 = std::clamp(x + 0.25f, 0.0f, 1.0f);
            dl->AddRectFilledMultiColor(ImVec2(p0.x + width * s0, p1.y - w::S(3)), ImVec2(p0.x + width * s1, p1.y), w::U32(w::accent, 0), w::U32(w::accent, 0.95f),
                                        w::U32(w::accent, 0.95f), w::U32(w::accent, 0));
        }
    }

    // ---- updates
    {
        float e = enter(0.16f), slide = (1 - e) * w::S(14);
        ImVec2 p0(margin, w::S(226) + slide), p1(size.x - margin, w::S(292) + slide);
        bool available = news == News::Available;
        static float glow = 0;
        glow += ((available ? 1.0f : 0.0f) - glow) * (1.0f - std::exp(-6.0f * ImGui::GetIO().DeltaTime));
        card(dl, p0, p1, e, w::mix(rgb(1, 1, 1, 0.07f), rgb(w::accent.x, w::accent.y, w::accent.z, 0.6f), glow));
        char line[160];
        const char* sub;
        switch (news) {
        case News::Checking: snprintf(line, sizeof line, "Version %s", kVersion); sub = "Looking for a new release..."; break;
        case News::UpToDate: snprintf(line, sizeof line, "Version %s", kVersion); sub = "You have the latest release."; break;
        case News::Available: snprintf(line, sizeof line, "Update available: %s", latest_tag.c_str()); sub = "Click Update: the new files are checked, then installed."; break;
        default: snprintf(line, sizeof line, "Version %s", kVersion); sub = "Could not check for updates (offline, or no release yet)."; break;
        }
        text(dl, ImVec2(p0.x + w::S(22), p0.y + w::S(12)), available ? w::accent : rgb(0.93f, 0.94f, 0.96f), line, e);
        text(dl, ImVec2(p0.x + w::S(22), p0.y + w::S(36)), rgb(0.58f, 0.62f, 0.68f), sub, e);
    }

    // ---- the three buttons
    {
        float e = enter(0.24f), slide = (1 - e) * w::S(14);
        float gap = w::S(12), width = (size.x - 2 * margin - 2 * gap) / 3, y = w::S(306) + slide, height = w::S(46);
        bool not_busy = !busy;
        bool can_inject = not_busy && (!have || (hooked && !injected));
        bool can_eject = not_busy && injected;
        bool can_update = not_busy;
        if (action(have ? "Inject" : "Install", ImVec2(margin, y), ImVec2(width, height), can_inject, true, e)) {
            {
                std::lock_guard g(S.lock);
                S.waiting = false;
            }
            start(Command::Inject);
        }
        if (action("Eject", ImVec2(margin + width + gap, y), ImVec2(width, height), can_eject, false, e)) {
            {
                std::lock_guard g(S.lock);
                S.waiting = false;  // it was ejected on purpose: do not inject it again by itself
            }
            start(Command::Eject);
        }
        std::string label = news == News::Available ? "Update to " + latest_tag : "Update";
        if (action(label.c_str(), ImVec2(margin + 2 * (width + gap), y), ImVec2(width, height), can_update, false, e)) start(Command::Update);
    }

    // ---- automatic injection
    {
        float e = enter(0.32f);
        ImGui::SetCursorScreenPos(ImVec2(margin, w::S(366) + (1 - e) * w::S(14)));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, e);
        ImGui::BeginChild("##auto", ImVec2(size.x - 2 * margin, w::S(38)), false, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        bool value = S.auto_inject;
        if (w::Toggle("Inject by itself when the game starts", &value)) {
            S.auto_inject = value;
            if (value) {
                std::lock_guard g(S.lock);
                S.waiting = true;
            }
        }
        if (ImGui::IsItemHovered()) W.hand = true;
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }

    // ---- the last message, which slides in when it changes
    {
        float e = enter(0.4f);
        float fresh = ease(std::clamp(static_cast<float>(now() - message_at) / 0.35f, 0.0f, 1.0f));
        ImVec2 a0(margin, w::S(412)), a1(size.x - margin, w::S(436));
        bool error = message.rfind("Error", 0) == 0;
        ImVec4 color = error ? rgb(0.95f, 0.45f, 0.45f) : rgb(0.66f, 0.70f, 0.76f);
        dl->AddCircleFilled(ImVec2(a0.x + w::S(5), a0.y + w::S(12)), w::S(3), w::U32(error ? color : w::accent, e * fresh), 12);
        dl->PushClipRect(ImVec2(a0.x + w::S(16), a0.y), ImVec2(a1.x, a1.y), true);
        text(dl, ImVec2(a0.x + w::S(18) + (1 - fresh) * w::S(12), a0.y + w::S(1)), color, message.c_str(), e * fresh);
        dl->PopClipRect();
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Left over by a previous update.
    std::error_code ec;
    for (const wchar_t* name : {kDll, kLauncher}) fs::remove(my_folder() / (std::wstring(name) + L".old"), ec);
    // Copies injected by earlier runs; the one still loaded in the game cannot be deleted.
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    std::wstring prefix = widen(std::string(product::kId)) + L"_";
    for (auto& entry : fs::directory_iterator(temp, ec)) {
        std::wstring name = entry.path().filename().wstring();
        if (name.rfind(prefix, 0) == 0 && entry.path().extension() == L".dll") fs::remove(entry.path(), ec);
    }

    if (!create_window()) {
        MessageBoxW(nullptr, L"Cannot create the window (Direct3D 11 is needed).", product::kName, MB_ICONERROR);
        return 1;
    }
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    w::scale = W.dpi;
    load_fonts();
    ImGui_ImplDX11_Init(W.device.Get(), W.context.Get());
    io.DisplaySize = ImVec2(static_cast<float>(W.width), static_cast<float>(W.height));

    ShowWindow(W.hwnd, SW_SHOW);
    SetForegroundWindow(W.hwnd);
    W.started = now();
    std::thread(watch).detach();
    std::thread(check_updates).detach();
    // First run with the launcher alone: fetch the menu without being asked.
    if (!installed()) start(Command::Inject);

    double last = now();
    MSG msg;
    bool running = true;
    while (running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;
        if (W.closing) {
            DestroyWindow(W.hwnd);
            continue;
        }
        // A finished update starts the new launcher and leaves.
        if (S.restart.exchange(false)) {
            std::wstring self = (my_folder() / kLauncher).wstring();
            STARTUPINFOW si{sizeof(si)};
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(self.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                DestroyWindow(W.hwnd);
                continue;
            }
            say("Updated. Start the launcher again by hand.");
        }
        double t = now();
        io.DeltaTime = static_cast<float>(std::clamp(t - last, 0.0005, 0.1));
        last = t;
        W.hand = false;
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        draw(ImVec2(static_cast<float>(W.width), static_cast<float>(W.height)));
        ImGui::Render();
        const float clear[4] = {0.043f, 0.051f, 0.067f, 1.0f};
        ID3D11RenderTargetView* target = W.view.Get();
        W.context->OMSetRenderTargets(1, &target, nullptr);
        W.context->ClearRenderTargetView(target, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        // The screen's refresh rate sets the pace; a minimised window sleeps.
        HRESULT hr = W.swap->Present(1, 0);
        if (hr == DXGI_STATUS_OCCLUDED || IsIconic(W.hwnd)) Sleep(50);
    }
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext();
    return 0;
}
