#include <Windows.h>

#include <d3d11.h>
#include <dxgi.h>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <chrono>
#include <cstdio>
#include <string>

#include "net_monitor.hpp"
#include "net_offsets.hpp"
#include "net_ui.hpp"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

namespace
{
    ID3D11Device* g_device = nullptr;
    ID3D11DeviceContext* g_context = nullptr;
    IDXGISwapChain* g_swap_chain = nullptr;
    ID3D11RenderTargetView* g_render_target = nullptr;

    void create_render_target()
    {
        ID3D11Texture2D* back_buffer = nullptr;

        if (SUCCEEDED(g_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer))) && back_buffer != nullptr)
        {
            g_device->CreateRenderTargetView(back_buffer, nullptr, &g_render_target);
            back_buffer->Release();
        }
    }

    void cleanup_render_target()
    {
        if (g_render_target != nullptr)
        {
            g_render_target->Release();
            g_render_target = nullptr;
        }
    }

    bool create_device(HWND window)
    {
        DXGI_SWAP_CHAIN_DESC description{};
        description.BufferCount = 2;
        description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        description.OutputWindow = window;
        description.SampleDesc.Count = 1;
        description.Windowed = TRUE;
        description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        const D3D_FEATURE_LEVEL levels[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
        D3D_FEATURE_LEVEL selected{};

        const HRESULT result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
            D3D11_SDK_VERSION, &description, &g_swap_chain, &g_device, &selected, &g_context);

        if (FAILED(result))
        {
            return false;
        }

        create_render_target();
        return true;
    }

    void cleanup_device()
    {
        cleanup_render_target();

        if (g_swap_chain != nullptr)
        {
            g_swap_chain->Release();
            g_swap_chain = nullptr;
        }

        if (g_context != nullptr)
        {
            g_context->Release();
            g_context = nullptr;
        }

        if (g_device != nullptr)
        {
            g_device->Release();
            g_device = nullptr;
        }
    }

    LRESULT WINAPI window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
    {
        if (ImGui_ImplWin32_WndProcHandler(window, message, wparam, lparam))
        {
            return TRUE;
        }

        switch (message)
        {
        case WM_SIZE:
            if (g_device != nullptr && wparam != SIZE_MINIMIZED)
            {
                cleanup_render_target();
                create_render_target();
            }
            return 0;

        case WM_SYSCOMMAND:
            if ((wparam & 0xfff0) == SC_KEYMENU)
            {
                return 0;
            }
            break;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        default:
            break;
        }

        return DefWindowProcW(window, message, wparam, lparam);
    }
}

int main()
{
    ImGui_ImplWin32_EnableDpiAwareness();

    const wchar_t* class_name = L"Sirius";
    const HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_CLASSDC;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = class_name;

    if (RegisterClassExW(&window_class) == 0)
    {
        std::printf("RegisterClassExW failed (%lu)\n", GetLastError());
        return 1;
    }

    RECT rectangle = { 0, 0, 1480, 900 };
    AdjustWindowRect(&rectangle, WS_OVERLAPPEDWINDOW, FALSE);

    const std::wstring title = L"0.751.0.7511602";
    HWND window = CreateWindowW(class_name, title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        rectangle.right - rectangle.left, rectangle.bottom - rectangle.top, nullptr, nullptr, instance, nullptr);

    if (window == nullptr)
    {
        std::printf("CreateWindowW failed (%lu)\n", GetLastError());
        UnregisterClassW(class_name, instance);
        return 1;
    }

    if (!create_device(window))
    {
        std::printf("u need direct x 11\n");
        DestroyWindow(window);
        UnregisterClassW(class_name, instance);
        return 1;
    }

    ShowWindow(window, SW_SHOWDEFAULT);
    UpdateWindow(window);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    float scale = ImGui_ImplWin32_GetDpiScaleForHwnd(window);
    if (scale <= 0.0f)
    {
        scale = 1.0f;
    }

    net::UiState ui;
    ui.fullscreen_window = true;

    ImFont* ui_font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 16.0f * scale);
    if (ui_font == nullptr)
    {
        ui_font = io.Fonts->AddFontDefault();
    }

    ImFont* mono_font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\consola.ttf", 15.0f * scale);
    if (mono_font == nullptr)
    {
        mono_font = ui_font;
    }

    ui.mono_font = mono_font;
    ui.mono_size = mono_font != nullptr && mono_font->LegacySize > 0.0f ? mono_font->LegacySize : 15.0f * scale;

    ImGui::StyleColorsDark();
    net::apply_style();
    ImGui::GetStyle().ScaleAllSizes(scale);

    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(g_device, g_context);

    net::NetMonitor monitor;
    monitor.connect_external();
    monitor.refresh();

    auto last_refresh = std::chrono::steady_clock::now();
    auto last_connect_attempt = std::chrono::steady_clock::now() - std::chrono::seconds(3);

    bool done = false;

    while (!done)
    {
        MSG message{};

        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);

            if (message.message == WM_QUIT)
            {
                done = true;
            }
        }

        if (done)
        {
            break;
        }

        const auto now = std::chrono::steady_clock::now();

        if (!monitor.attached() && now - last_connect_attempt >= std::chrono::seconds(2))
        {
            last_connect_attempt = now;
            monitor.connect_external();
        }

        if (!ui.pause_refresh && now - last_refresh >= std::chrono::milliseconds(ui.refresh_ms))
        {
            last_refresh = now;
            monitor.refresh();
        }

        monitor.drain_events();

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        net::draw_inspector(monitor, ui);

        ImGui::Render();

        const float clear_color[4] = { 0.035f, 0.042f, 0.055f, 1.0f };
        g_context->OMSetRenderTargets(1, &g_render_target, nullptr);
        g_context->ClearRenderTargetView(g_render_target, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_swap_chain->Present(1, 0);
    }

    monitor.disconnect();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    cleanup_device();
    DestroyWindow(window);
    UnregisterClassW(class_name, instance);
    return 0;
}
