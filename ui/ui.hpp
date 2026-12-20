#pragma once

#include <imgui.h>

namespace net
{
    class NetMonitor;

    struct UiState
    {
        bool fullscreen_window = false;
        bool internal_mode = false;
        bool pause_refresh = false;
        bool auto_scroll = true;
        int live_filter = 0; // 0 = all, 1 = inbound, 2 = outbound
        int refresh_ms = 50;
        char entry_filter[128] = {};
        char outbound_filter[128] = {};
        char shared_filter[128] = {};
        char live_filter_text[128] = {};
        ImFont* mono_font = nullptr;
        float mono_size = 15.0f;
    };

    void apply_style();
    void draw_inspector(NetMonitor& monitor, UiState& ui, bool* open = nullptr);
}
