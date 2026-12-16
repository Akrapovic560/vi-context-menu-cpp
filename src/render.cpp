#include "render.hpp"
#include "bridge.hpp"
#include "input.hpp"
#include "ui.hpp"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <d3d11.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dxgi1_2.h>
#include <thread>
#include <vector>
#include <wrl/client.h>

#ifdef VI_WITH_SHOT
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#endif

using Microsoft::WRL::ComPtr;

namespace {
struct Device {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIDevice> dxgi;

    bool create() {
        D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1};
        D3D_FEATURE_LEVEL got;
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 2,
                                       D3D11_SDK_VERSION, &device, &got, &context);
        if (FAILED(hr))
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 2,
                                   D3D11_SDK_VERSION, &device, &got, &context);
        if (FAILED(hr)) return false;
        return SUCCEEDED(device.As(&dxgi));
    }
};

// The font: Windows' own Segoe UI when present (not shipped with the program), else ImGui's.
void load_fonts(float pixels) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    ImFontConfig config;
    config.OversampleH = 3;
    config.OversampleV = 2;
    config.PixelSnapH = false;
    ImFont* body = nullptr;
    wchar_t dir[MAX_PATH]{};
    GetWindowsDirectoryW(dir, MAX_PATH);
    std::wstring wide = std::wstring(dir) + L"\\Fonts\\segoeui.ttf";
    std::string path(wide.begin(), wide.end());
    if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES)
        body = io.Fonts->AddFontFromFileTTF(path.c_str(), pixels, &config, io.Fonts->GetGlyphRangesDefault());
    if (!body) {
        config.SizePixels = pixels;
        io.Fonts->AddFontDefault(&config);
    }
    // A bigger one for titles.
    ImFontConfig title = config;
    std::string bold = std::string(wide.begin(), wide.end());
    bold.replace(bold.size() - 11, 11, "segoeuib.ttf");
    ImFont* big = nullptr;
    if (GetFileAttributesA(bold.c_str()) != INVALID_FILE_ATTRIBUTES)
        big = io.Fonts->AddFontFromFileTTF(bold.c_str(), pixels * 1.22f, &title, io.Fonts->GetGlyphRangesDefault());
    if (!big) io.Fonts->AddFontDefault(&title);
    io.Fonts->Build();
    ui::set_fonts(body ? io.Fonts->Fonts[0] : io.Fonts->Fonts[0], io.Fonts->Fonts.Size > 1 ? io.Fonts->Fonts[1] : io.Fonts->Fonts[0]);
}

// Feeds ImGui the events the hooks collected.
void feed(ImGuiIO& io, float width, float height) {
    for (const input::Event& e : input::drain()) {
        io.AddMousePosEvent(e.x * width, e.y * height);
        if (e.kind == input::Event::Button) io.AddMouseButtonEvent(e.button, e.down);
        if (e.kind == input::Event::Wheel) io.AddMouseWheelEvent(0, e.wheel);
    }
    float x, y;
    input::cursor(&x, &y);
    io.AddMousePosEvent(x * width, y * height);
}

// ---- the window over the game ----------------------------------------------------------------------

std::atomic<bool> g_stop{false};
std::thread g_thread;

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(window, message, wp, lp);
}

struct Overlay {
    Device gpu;
    HWND window = nullptr;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<IDCompositionDevice> composition;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<ID3D11RenderTargetView> view;
    int width = 0, height = 0;
    bool shown = false;
    float font_for = 0;

    bool create_window() {
        WNDCLASSEXW cls{sizeof(cls)};
        cls.lpfnWndProc = window_proc;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = L"VIContextMenuOverlay";
        RegisterClassExW(&cls);
        window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                 cls.lpszClassName, L"", WS_POPUP, 0, 0, 640, 360, nullptr, nullptr, cls.hInstance, nullptr);
        return window != nullptr;
    }

    bool create_swap(int w, int h) {
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        if (FAILED(gpu.dxgi->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = w;
        desc.Height = h;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        if (FAILED(factory->CreateSwapChainForComposition(gpu.device.Get(), &desc, nullptr, &swap))) return false;
        if (FAILED(DCompositionCreateDevice(gpu.dxgi.Get(), IID_PPV_ARGS(&composition)))) return false;
        if (FAILED(composition->CreateTargetForHwnd(window, TRUE, &target))) return false;
        if (FAILED(composition->CreateVisual(&visual))) return false;
        visual->SetContent(swap.Get());
        target->SetRoot(visual.Get());
        composition->Commit();
        width = w;
        height = h;
        return make_view();
    }

    bool make_view() {
        ComPtr<ID3D11Texture2D> back;
        if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
        return SUCCEEDED(gpu.device->CreateRenderTargetView(back.Get(), nullptr, &view));
    }

    void resize(int w, int h) {
        if (w == width && h == height) return;
        view.Reset();
        gpu.context->OMSetRenderTargets(0, nullptr, nullptr);
        if (SUCCEEDED(swap->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0))) {
            width = w;
            height = h;
            make_view();
        }
    }

    void show(bool on) {
        if (on == shown) return;
        shown = on;
        ShowWindow(window, on ? SW_SHOWNOACTIVATE : SW_HIDE);
    }
};

void run_window() {
    Overlay o;
    if (!o.gpu.create() || !o.create_window()) {
        log_line("overlay: no Direct3D 11 device or window");
        return;
    }
    // The size of the first game window found; the swap chain follows it.
    RECT area{};
    int w = 1920, h = 1080;
    if (input::game_area(&area)) {
        w = area.right - area.left;
        h = area.bottom - area.top;
    }
    if (!o.create_swap(w, h)) {
        log_line("overlay: no swap chain");
        return;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui_ImplDX11_Init(o.gpu.device.Get(), o.gpu.context.Get());
    ui::init_style();
    log_line("overlay: ready");

    LARGE_INTEGER freq, last;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    while (!g_stop) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        bool front = input::game_area(&area);
        bool draw = front && ui::wants_frame();
        if (!draw) {
            o.show(false);
            Sleep(10);
            QueryPerformanceCounter(&last);
            continue;
        }
        int gw = area.right - area.left, gh = area.bottom - area.top;
        SetWindowPos(o.window, HWND_TOPMOST, area.left, area.top, gw, gh, SWP_NOACTIVATE | SWP_NOSENDCHANGING);
        o.resize(gw, gh);
        float pixels = std::max(15.0f, std::round(static_cast<float>(gh) / 1080.0f * 18.0f));
        if (pixels != o.font_for) {
            ImGui_ImplDX11_InvalidateDeviceObjects();
            load_fonts(pixels);
            o.font_for = pixels;
        }
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        float dt = static_cast<float>(now.QuadPart - last.QuadPart) / static_cast<float>(freq.QuadPart);
        last = now;
        io.DeltaTime = std::clamp(dt, 1.0f / 500.0f, 0.1f);
        io.DisplaySize = ImVec2(static_cast<float>(o.width), static_cast<float>(o.height));
        feed(io, static_cast<float>(o.width), static_cast<float>(o.height));
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        ui::draw(io.DisplaySize, bridge::snapshot());
        ImGui::Render();
        const float clear[4] = {0, 0, 0, 0};
        ID3D11RenderTargetView* targets[] = {o.view.Get()};
        o.gpu.context->OMSetRenderTargets(1, targets, nullptr);
        o.gpu.context->ClearRenderTargetView(o.view.Get(), clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        o.show(true);
        o.swap->Present(1, 0); // the screen's refresh rate sets the pace
    }
    o.show(false);
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext();
    DestroyWindow(o.window);
    UnregisterClassW(L"VIContextMenuOverlay", GetModuleHandleW(nullptr));
}
}  // namespace

namespace render {
bool start() {
    g_stop = false;
    g_thread = std::thread(run_window);
    return true;
}

void stop() {
    g_stop = true;
    if (g_thread.joinable()) g_thread.join();
}

#ifndef VI_WITH_SHOT
bool shoot(const std::wstring&, int, int, int, Script) { return false; }
#else
bool shoot(const std::wstring& path, int width, int height, int frames, Script script) {
    Device gpu;
    if (!gpu.create()) return false;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> texture, staging;
    if (FAILED(gpu.device->CreateTexture2D(&desc, nullptr, &texture))) return false;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(gpu.device->CreateTexture2D(&desc, nullptr, &staging))) return false;
    ComPtr<ID3D11RenderTargetView> view;
    if (FAILED(gpu.device->CreateRenderTargetView(texture.Get(), nullptr, &view))) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui_ImplDX11_Init(gpu.device.Get(), gpu.context.Get());
    load_fonts(std::max(15.0f, std::round(static_cast<float>(height) / 1080.0f * 18.0f)));
    ui::init_style();
    for (int frame = 0; frame < frames; ++frame) {
        io.DeltaTime = 1.0f / 60.0f;
        io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        ImGui_ImplDX11_NewFrame();
        if (script) script(frame, width, height);
        ImGui::NewFrame();
        ui::draw(io.DisplaySize, bridge::snapshot());
        ImGui::Render();
        const float clear[4] = {0, 0, 0, 0};
        ID3D11RenderTargetView* targets[] = {view.Get()};
        gpu.context->OMSetRenderTargets(1, targets, nullptr);
        gpu.context->ClearRenderTargetView(view.Get(), clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }
    gpu.context->CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE map{};
    bool ok = SUCCEEDED(gpu.context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map));
    if (ok) {
        // Over a backdrop that looks like a game scene: the interface is premultiplied.
        std::vector<uint8_t> out(static_cast<size_t>(width) * height * 3);
        for (int y = 0; y < height; ++y) {
            const uint8_t* row = static_cast<const uint8_t*>(map.pData) + static_cast<size_t>(y) * map.RowPitch;
            float t = static_cast<float>(y) / height;
            float bg[3] = {44 + 120 * (1 - t) * (1 - t), 58 + 70 * (1 - t), 84 + 40 * (1 - t) - 30 * t};
            for (int x = 0; x < width; ++x) {
                float s = 1.0f + 0.12f * std::sin(x * 0.011f + y * 0.004f);
                float a = row[x * 4 + 3] / 255.0f;
                for (int c = 0; c < 3; ++c) {
                    float v = row[x * 4 + c] + bg[c] * s * (1 - a);
                    out[(static_cast<size_t>(y) * width + x) * 3 + c] = static_cast<uint8_t>(std::clamp(v, 0.0f, 255.0f));
                }
            }
        }
        std::string narrow(path.begin(), path.end());
        stbi_write_png(narrow.c_str(), width, height, 3, out.data(), width * 3);
        gpu.context->Unmap(staging.Get(), 0);
    }
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext();
    return ok;
}
#endif
}  // namespace render
