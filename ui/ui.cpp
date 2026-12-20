#include "ui.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "../net/monitor.hpp"
#include "../net_offsets.hpp"

namespace net
{
    namespace
    {
        using clock_type = std::chrono::steady_clock;

        const ImVec4 color_green(0.43f, 0.86f, 0.62f, 1.0f);
        const ImVec4 color_amber(1.0f, 0.74f, 0.34f, 1.0f);
        const ImVec4 color_red(1.0f, 0.45f, 0.45f, 1.0f);
        const ImVec4 color_cyan(0.39f, 0.85f, 0.87f, 1.0f);
        const ImVec4 color_orange(1.0f, 0.66f, 0.32f, 1.0f);
        const ImVec4 color_dim(0.55f, 0.60f, 0.70f, 1.0f);

        constexpr ImGuiTableFlags table_flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp |
            ImGuiTableFlags_NoBordersInBody;

        std::string hex(const std::uint64_t value)
        {
            char buffer[32] = {};
            std::snprintf(buffer, sizeof(buffer), "0x%llX", static_cast<unsigned long long>(value));
            return buffer;
        }

        std::string lower_ascii(const std::string& text)
        {
            std::string result = text;

            for (char& character : result)
            {
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            }

            return result;
        }

        bool contains_ci(const std::string& haystack, const std::string& lower_needle)
        {
            if (lower_needle.empty())
            {
                return true;
            }

            if (haystack.size() < lower_needle.size())
            {
                return false;
            }

            const std::size_t last = haystack.size() - lower_needle.size();

            for (std::size_t start = 0; start <= last; ++start)
            {
                std::size_t offset = 0;

                while (offset < lower_needle.size() &&
                    static_cast<char>(std::tolower(static_cast<unsigned char>(haystack[start + offset]))) == lower_needle[offset])
                {
                    ++offset;
                }

                if (offset == lower_needle.size())
                {
                    return true;
                }
            }

            return false;
        }

        std::string format_age(const clock_type::time_point captured)
        {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(clock_type::now() - captured).count();

            if (elapsed <= 0)
            {
                return "0 ms";
            }

            if (elapsed < 1000)
            {
                return std::to_string(elapsed) + " ms";
            }

            char buffer[32] = {};
            std::snprintf(buffer, sizeof(buffer), "%.1f s", static_cast<double>(elapsed) / 1000.0);
            return buffer;
        }

        void mono_text(const UiState& ui, const std::string& text)
        {
            ImGui::PushFont(ui.mono_font, ui.mono_size);
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopFont();
        }

        void cell_text(const std::string& text, const char* fallback = "-")
        {
            if (text.empty())
            {
                ImGui::TextDisabled("%s", fallback);
            }
            else
            {
                ImGui::TextUnformatted(text.c_str());
            }
        }

        void cell_mono(const UiState& ui, const std::string& text)
        {
            ImGui::PushFont(ui.mono_font, ui.mono_size);
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopFont();
        }

        std::size_t entry_count(const Snapshot& snapshot)
        {
            return snapshot.entries != nullptr ? snapshot.entries->size() : 0;
        }

        void empty_state(const char* text)
        {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, color_dim);
            ImGui::TextWrapped("%s", text);
            ImGui::PopStyleColor();
        }

        void code_block(const UiState& ui, const char* id, const char* code)
        {
            int lines = 1;
            for (const char* cursor = code; *cursor != '\0'; ++cursor)
            {
                if (*cursor == '\n')
                {
                    ++lines;
                }
            }

            ImGui::PushFont(ui.mono_font, ui.mono_size);
            const float line_height = ImGui::GetTextLineHeight();
            ImGui::PopFont();

            const float height = line_height * static_cast<float>(lines) + 20.0f;

            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.032f, 0.040f, 0.056f, 1.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 9.0f));
            ImGui::BeginChild(id, ImVec2(0.0f, height), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);

            ImGui::PushFont(ui.mono_font, ui.mono_size);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.88f, 0.95f, 1.0f));
            ImGui::TextUnformatted(code);
            ImGui::PopStyleColor();
            ImGui::PopFont();

            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
        }

        void draw_overview(const NetMonitor& monitor, const UiState& ui)
        {
            const Snapshot& snapshot = monitor.snapshot();

            if (ImGui::BeginChild("##overview_scroll", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None))
            {
                if (!snapshot.attached)
                {
                    ImGui::TextColored(color_amber, "Not connected");
                    ImGui::Spacing();
                    ImGui::TextWrapped("Start RobloxPlayerBeta, join a game, then press Connect. The example scans private writable memory for the Network::Client vtable and checks the MegaReplicator vtable at Client+0x280.");
                    ImGui::Spacing();
                    ImGui::BulletText("Build: %s", offsets::build);
                    ImGui::BulletText("Read-only: the example does not write to the game.");
                    ImGui::BulletText("The standalone app polls memory. Inbound events need the hook shown in the last tab.");
                }
                else if (!snapshot.client_ok)
                {
                    if (!snapshot.version_matches)
                    {
                        ImGui::TextColored(color_red, "Build mismatch");
                        ImGui::Spacing();
                        ImGui::TextWrapped("This example is for build %s. The game reports build %s. The offsets do not match, so the example does not scan memory. Use the game version that matches the offsets, or get the offsets for the new build.", offsets::build, snapshot.version.c_str());
                        ImGui::Spacing();
                        ImGui::BulletText("Module base: %s", hex(snapshot.base).c_str());
                        ImGui::BulletText("Module size: %s", hex(static_cast<std::uint64_t>(snapshot.module_size)).c_str());
                    }
                    else
                    {
                        ImGui::TextColored(color_amber, "%s", snapshot.status.c_str());
                        ImGui::Spacing();
                        ImGui::TextWrapped("The module is open, but the Network::Client object is not found yet. Join a game. The scan repeats every 2 seconds, or press Refresh now.");
                        ImGui::Spacing();
                        ImGui::BulletText("Module base: %s", hex(snapshot.base).c_str());
                        ImGui::BulletText("Module size: %s", hex(static_cast<std::uint64_t>(snapshot.module_size)).c_str());
                        ImGui::BulletText("Build: %s", snapshot.version.empty() ? "version not found in the file" : snapshot.version.c_str());
                        ImGui::BulletText("Client vtable RVA: %s", hex(offsets::client_vtable).c_str());
                        ImGui::BulletText("MegaReplicator vtable RVA: %s", hex(offsets::mega_vtable).c_str());
                    }
                }
                else
                {
                    ImGui::SeparatorText("Replication chain");

                    if (ImGui::BeginTable("##chain", 3,
                            ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                    {
                        ImGui::TableSetupColumn("Object", ImGuiTableColumnFlags_WidthStretch, 1.7f);
                        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthStretch, 2.4f);
                        ImGui::TableSetupColumn("Check", ImGuiTableColumnFlags_WidthStretch, 1.4f);
                        ImGui::TableHeadersRow();

                        auto chain_row = [&](const char* name, const std::string& address, const std::string& check,
                                             const ImVec4& check_color)
                        {
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            ImGui::TextUnformatted(name);
                            ImGui::TableNextColumn();
                            mono_text(ui, address);
                            ImGui::TableNextColumn();
                            ImGui::TextColored(check_color, "%s", check.c_str());
                        };

                        const std::string version_check = snapshot.version.empty()
                            ? "version not found"
                            : "build " + snapshot.version;
                        chain_row("RobloxPlayerBeta.exe",
                            hex(snapshot.base) + " size " + hex(static_cast<std::uint64_t>(snapshot.module_size)),
                            version_check,
                            snapshot.version.empty() ? color_amber : (snapshot.version_matches ? color_green : color_red));

                        chain_row("Network::Client", hex(snapshot.client), "vtable OK", color_green);
                        chain_row("MegaReplicator (Client+0x280)", hex(snapshot.mega), "vtable OK", color_green);

                        const std::size_t table_entries = entry_count(snapshot);
                        const std::string table_check = !snapshot.table.valid
                            ? "check failed"
                            : (table_entries == 0 ? "no readable entries"
                                                  : "OK, " + std::to_string(table_entries) + " entries");
                        chain_row("Event table (Mega+0x5F0)",
                            hex(snapshot.table.begin) + " .. " + hex(snapshot.table.end), table_check,
                            !snapshot.table.valid ? color_red : (table_entries > 0 ? color_green : color_amber));

                        chain_row("Replicator vector mirror (Client+0xA40)",
                            hex(snapshot.client_vector_begin) + " == " + hex(snapshot.mega_vector_begin),
                            snapshot.mirror_ok ? "mirrors Mega+0x7C0" : "mismatch",
                            snapshot.mirror_ok ? color_green : color_amber);

                        chain_row("Shared queue mirrors (Client+0xAC0/+0xAD8)",
                            hex(snapshot.mega_shared0_begin) + " / " + hex(snapshot.mega_shared1_begin),
                            snapshot.shared_mirror_ok ? "mirror Mega+0x840/+0x858" : "mismatch",
                            snapshot.shared_mirror_ok ? color_green : color_amber);

                        chain_row("Common ID (Mega+0x870)", hex(snapshot.common_id), "snapshot", color_cyan);

                        ImGui::EndTable();
                    }

                    ImGui::Spacing();
                    ImGui::SeparatorText("Counters");

                    const float spacing = ImGui::GetStyle().ItemSpacing.x;
                    const float width = (ImGui::GetContentRegionAvail().x - spacing * 5.0f) / 6.0f;
                    char outbound_label[32] = {};
                    char shared_label[32] = {};
                    std::snprintf(outbound_label, sizeof(outbound_label), "Outbound (%d s)", recent_window_seconds);
                    std::snprintf(shared_label, sizeof(shared_label), "Shared (%d s)", recent_window_seconds);

                    const std::string values[6] = {
                        std::to_string(snapshot.replicators.size()),
                        std::to_string(entry_count(snapshot)),
                        std::to_string(snapshot.recent_outbound.size()),
                        std::to_string(snapshot.recent_shared.size()),
                        std::to_string(monitor.log().size()),
                        std::to_string(snapshot.poll_count),
                    };
                    const char* labels[6] = {
                        "Replicators",
                        "Event entries",
                        outbound_label,
                        shared_label,
                        "Live log rows",
                        "Polls",
                    };
                    const ImVec4 colors[6] = { color_cyan, color_cyan, color_green, color_amber, color_green, color_dim };

                    for (int index = 0; index < 6; ++index)
                    {
                        ImGui::PushID(index);
                        ImGui::BeginChild("##card", ImVec2(width, ImGui::GetFrameHeight() * 1.95f), ImGuiChildFlags_Borders);
                        ImGui::TextDisabled("%s", labels[index]);
                        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3f);
                        ImGui::PushStyleColor(ImGuiCol_Text, colors[index]);
                        ImGui::TextUnformatted(values[index].c_str());
                        ImGui::PopStyleColor();
                        ImGui::PopFont();
                        ImGui::EndChild();
                        ImGui::PopID();

                        if (index != 5)
                        {
                            ImGui::SameLine();
                        }
                    }

                    ImGui::Spacing();
                    ImGui::TextDisabled("Last refresh: %.1f ms | Updated: %s ago", snapshot.last_refresh_ms,
                        format_age(snapshot.updated).c_str());

                    ImGui::Spacing();
                    ImGui::SeparatorText("What this shows");
                    ImGui::BulletText("The 40-byte event table at MegaReplicator+0x5F0: every event name, class, and category that the client registered.");
                    ImGui::BulletText("The Replicator vector at MegaReplicator+0x7C0 and the outbound queue in each Replicator. The Outbound tab keeps rows seen in the last %d seconds.", recent_window_seconds);
                    ImGui::BulletText("The two shared outbound queues at MegaReplicator+0x840 and +0x858. The Shared tab keeps rows seen in the last %d seconds.", recent_window_seconds);
                    ImGui::BulletText("The live log. Queue rows come from polling and pass the same checks. Inbound rows need a hook.");
                    ImGui::Spacing();
                    ImGui::TextDisabled("Read-only monitor. Argument contents past pointers were not decoded in the offset notes.");
                    ImGui::TextDisabled("Offsets are valid only for build %s. Recheck after every update.", offsets::build);
                }
            }

            ImGui::EndChild();
        }

        void draw_event_table(const NetMonitor& monitor, UiState& ui)
        {
            const Snapshot& snapshot = monitor.snapshot();

            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22.0f);
            ImGui::InputTextWithHint("##entry_filter", "Filter event, class, or category", ui.entry_filter,
                IM_ARRAYSIZE(ui.entry_filter));
            ImGui::SameLine();
            ImGui::TextDisabled("%zu entries at MegaReplicator+0x5F0 (40 bytes each)", entry_count(snapshot));
            ImGui::TextDisabled("Entry +0x20 points to a Reflection::EventDesc descriptor. Its fields point to the std::string objects for the event name, class, and category.");

            if (!snapshot.client_ok)
            {
                empty_state("Waiting for Network::Client. Once the client object is found, the event entry table is read from MegaReplicator+0x5F0.");
                return;
            }

            if (!snapshot.table.valid)
            {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, color_amber);
                ImGui::TextWrapped("%s", snapshot.table.message.c_str());
                ImGui::PopStyleColor();
                ImGui::TextDisabled("Vector: begin %s | end %s | capacity %s",
                    hex(snapshot.table.begin).c_str(), hex(snapshot.table.end).c_str(),
                    hex(snapshot.table.capacity).c_str());
                return;
            }

            if (snapshot.entries == nullptr || snapshot.entries->empty())
            {
                empty_state(snapshot.table.message.empty()
                    ? "No event entries yet. Join a game so the client registers events."
                    : snapshot.table.message.c_str());
                return;
            }

            const std::string filter = lower_ascii(ui.entry_filter);
            std::vector<const EventEntryRow*> rows;
            rows.reserve(snapshot.entries->size());

            for (const EventEntryRow& entry : *snapshot.entries)
            {
                if (contains_ci(entry.name, filter) || contains_ci(entry.class_name, filter) ||
                    contains_ci(entry.category, filter))
                {
                    rows.push_back(&entry);
                }
            }

            if (rows.empty())
            {
                empty_state("No event entries match the filter.");
                return;
            }

            const ImVec2 table_size(0.0f, ImGui::GetContentRegionAvail().y);
            if (table_size.y < 40.0f)
            {
                return;
            }

            if (ImGui::BeginTable("##entries", 6, table_flags, table_size))
            {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("Index", ImGuiTableColumnFlags_WidthFixed, 65.0f);
                ImGui::TableSetupColumn("Event name", ImGuiTableColumnFlags_WidthStretch, 3.0f);
                ImGui::TableSetupColumn("Class", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthFixed, 110.0f);
                ImGui::TableSetupColumn("Entry", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Descriptor", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableHeadersRow();

                ImGuiListClipper clipper;
                clipper.Begin(static_cast<int>(rows.size()));

                while (clipper.Step())
                {
                    for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                    {
                        const EventEntryRow& entry = *rows[static_cast<std::size_t>(index)];
                        ImGui::PushID(index);
                        ImGui::TableNextRow();

                        ImGui::TableNextColumn();
                        ImGui::Text("%llu", static_cast<unsigned long long>(entry.index));

                        ImGui::TableNextColumn();
                        cell_text(entry.name, "(unnamed)");

                        ImGui::TableNextColumn();
                        cell_text(entry.class_name, "-");

                        ImGui::TableNextColumn();
                        cell_text(entry.category, "-");

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(entry.address));

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(entry.descriptor));

                        ImGui::PopID();
                    }
                }

                ImGui::EndTable();
            }
        }

        void draw_outbound(const NetMonitor& monitor, UiState& ui)
        {
            const Snapshot& snapshot = monitor.snapshot();

            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22.0f);
            ImGui::InputTextWithHint("##outbound_filter", "Filter event, class, or target", ui.outbound_filter,
                IM_ARRAYSIZE(ui.outbound_filter));
            ImGui::SameLine();
            ImGui::TextDisabled("%zu queued now | %zu seen in the last %d s", snapshot.outbound.size(),
                snapshot.recent_outbound.size(), recent_window_seconds);

            if (!snapshot.replicators_message.empty())
            {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, color_amber);
                ImGui::TextWrapped("%s", snapshot.replicators_message.c_str());
                ImGui::PopStyleColor();
            }

            if (snapshot.recent_outbound.empty())
            {
                const std::string message = "No outbound EventInvocationItem seen yet. The per-Replicator queues also carry other item types (for example CFrameAcknowledgementItem); only EventInvocationItem rows appear here. Queues drain fast, so this tab keeps rows seen in the last " + std::to_string(recent_window_seconds) + " seconds. To catch every item, hook the builder base+0x4C90F80 and call poll_queues_now() (see the last tab).";
                empty_state(message.c_str());
                return;
            }

            const std::string filter = lower_ascii(ui.outbound_filter);
            std::vector<const OutboundRow*> rows;
            rows.reserve(snapshot.recent_outbound.size());

            for (const OutboundRow& row : snapshot.recent_outbound)
            {
                if (contains_ci(row.event_name, filter) || contains_ci(row.class_name, filter) ||
                    contains_ci(row.target_name, filter) || contains_ci(row.replicator_kind, filter))
                {
                    rows.push_back(&row);
                }
            }

            if (rows.empty())
            {
                empty_state("No outbound items match the filter.");
                return;
            }

            const ImVec2 table_size(0.0f, ImGui::GetContentRegionAvail().y);
            if (table_size.y < 40.0f)
            {
                return;
            }

            if (ImGui::BeginTable("##outbound", 9, table_flags, table_size))
            {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("Rep", ImGuiTableColumnFlags_WidthFixed, 50.0f);
                ImGui::TableSetupColumn("Seen", ImGuiTableColumnFlags_WidthFixed, 75.0f);
                ImGui::TableSetupColumn("Event name", ImGuiTableColumnFlags_WidthStretch, 2.5f);
                ImGui::TableSetupColumn("Target class", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupColumn("Target name", ImGuiTableColumnFlags_WidthStretch, 2.0f);
                ImGui::TableSetupColumn("Args ptr", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Timestamp", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Common ID", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableHeadersRow();

                ImGuiListClipper clipper;
                clipper.Begin(static_cast<int>(rows.size()));

                while (clipper.Step())
                {
                    for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                    {
                        const OutboundRow& row = *rows[static_cast<std::size_t>(index)];
                        ImGui::PushID(index);
                        ImGui::TableNextRow();

                        ImGui::TableNextColumn();
                        ImGui::Text("%u", row.replicator_index);

                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", format_age(row.seen).c_str());

                        ImGui::TableNextColumn();
                        cell_text(row.event_name, "(unnamed)");

                        ImGui::TableNextColumn();
                        cell_text(row.class_name, "-");

                        ImGui::TableNextColumn();
                        cell_text(row.target_name, "-");

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(row.args));

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(row.timestamp));

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(row.common_id));

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(row.item));

                        ImGui::PopID();
                    }
                }

                ImGui::EndTable();
            }
        }

        void draw_shared(const NetMonitor& monitor, UiState& ui)
        {
            const Snapshot& snapshot = monitor.snapshot();

            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22.0f);
            ImGui::InputTextWithHint("##shared_filter", "Filter event, class, or target", ui.shared_filter,
                IM_ARRAYSIZE(ui.shared_filter));
            ImGui::SameLine();
            ImGui::TextDisabled("%zu queued now | %zu seen in the last %d s", snapshot.shared.size(),
                snapshot.recent_shared.size(), recent_window_seconds);

            if (!snapshot.shared_message.empty())
            {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, color_amber);
                ImGui::TextWrapped("%s", snapshot.shared_message.c_str());
                ImGui::PopStyleColor();
            }

            if (snapshot.recent_shared.empty())
            {
                const std::string message = "No shared EventInvocationItem seen yet. The shared queues at MegaReplicator+0x840 and +0x858 drain very fast, so this tab keeps rows seen in the last " + std::to_string(recent_window_seconds) + " seconds. To catch every item, hook the builder base+0x4C90F80 and call poll_queues_now() (see the last tab). That hook covers the main builder path only. The notes also list the shared push helper base+0x4CB81B0 and a second push site base+0x4CBDEDB; this example does not hook those.";
                empty_state(message.c_str());
                return;
            }

            const std::string filter = lower_ascii(ui.shared_filter);
            std::vector<const SharedRow*> rows;
            rows.reserve(snapshot.recent_shared.size());

            for (const SharedRow& row : snapshot.recent_shared)
            {
                if (contains_ci(row.event_name, filter) || contains_ci(row.class_name, filter) ||
                    contains_ci(row.target_name, filter))
                {
                    rows.push_back(&row);
                }
            }

            if (rows.empty())
            {
                empty_state("No shared items match the filter.");
                return;
            }

            const ImVec2 table_size(0.0f, ImGui::GetContentRegionAvail().y);
            if (table_size.y < 40.0f)
            {
                return;
            }

            if (ImGui::BeginTable("##shared", 9, table_flags, table_size))
            {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("Queue", ImGuiTableColumnFlags_WidthFixed, 55.0f);
                ImGui::TableSetupColumn("Seen", ImGuiTableColumnFlags_WidthFixed, 75.0f);
                ImGui::TableSetupColumn("Event name", ImGuiTableColumnFlags_WidthStretch, 2.5f);
                ImGui::TableSetupColumn("Target class", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupColumn("Target name", ImGuiTableColumnFlags_WidthStretch, 2.0f);
                ImGui::TableSetupColumn("Args span", ImGuiTableColumnFlags_WidthFixed, 95.0f);
                ImGui::TableSetupColumn("Args begin", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Event object", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableHeadersRow();

                ImGuiListClipper clipper;
                clipper.Begin(static_cast<int>(rows.size()));

                while (clipper.Step())
                {
                    for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                    {
                        const SharedRow& row = *rows[static_cast<std::size_t>(index)];
                        ImGui::PushID(index);
                        ImGui::TableNextRow();

                        ImGui::TableNextColumn();
                        ImGui::Text("%d", row.queue);

                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", format_age(row.seen).c_str());

                        ImGui::TableNextColumn();
                        cell_text(row.event_name, "(unnamed)");

                        ImGui::TableNextColumn();
                        cell_text(row.class_name, "-");

                        ImGui::TableNextColumn();
                        cell_text(row.target_name, "-");

                        ImGui::TableNextColumn();
                        const std::uint64_t span = row.args_end > row.args_begin ? row.args_end - row.args_begin : 0;
                        ImGui::Text("%llu B", static_cast<unsigned long long>(span));

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(row.args_begin));

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(row.event_object));

                        ImGui::TableNextColumn();
                        cell_mono(ui, hex(row.item));

                        ImGui::PopID();
                    }
                }

                ImGui::EndTable();
            }
        }

        void draw_replicators(const NetMonitor& monitor, const UiState& ui)
        {
            const Snapshot& snapshot = monitor.snapshot();

            ImGui::TextDisabled("Vector at MegaReplicator+0x7C0. Queue fields: count +0x3BE8, sentinel +0x3BF0/+0x3BF8.");
            ImGui::SameLine();
            const std::string mirror = !snapshot.client_ok
                ? "Client mirror: not available"
                : (snapshot.mirror_ok ? "Client mirror: OK" : "Client mirror: mismatch");
            const ImVec4 mirror_color = !snapshot.client_ok ? color_dim : (snapshot.mirror_ok ? color_green : color_amber);
            ImGui::TextColored(mirror_color, "%s", mirror.c_str());

            if (!snapshot.replicators_message.empty() && !snapshot.replicators.empty())
            {
                ImGui::Spacing();
                ImGui::TextColored(color_amber, "%s", snapshot.replicators_message.c_str());
            }

            if (snapshot.replicators.empty())
            {
                empty_state(snapshot.replicators_message.empty()
                    ? "No replicators yet. Join a game so a ClientReplicator exists."
                    : snapshot.replicators_message.c_str());
                return;
            }

            const ImVec2 table_size(0.0f, ImGui::GetContentRegionAvail().y);
            if (table_size.y < 40.0f)
            {
                return;
            }

            if (ImGui::BeginTable("##replicators", 8, table_flags, table_size))
            {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("Index", ImGuiTableColumnFlags_WidthFixed, 55.0f);
                ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Vtable", ImGuiTableColumnFlags_WidthFixed, 125.0f);
                ImGui::TableSetupColumn("Queue count", ImGuiTableColumnFlags_WidthFixed, 100.0f);
                ImGui::TableSetupColumn("Polled", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                ImGui::TableSetupColumn("Back pointer (+0x3B58)", ImGuiTableColumnFlags_WidthFixed, 170.0f);
                ImGui::TableSetupColumn("Dispatch dword (+0xF8)", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableHeadersRow();

                for (std::size_t index = 0; index < snapshot.replicators.size(); ++index)
                {
                    const ReplicatorRow& row = snapshot.replicators[index];
                    ImGui::PushID(static_cast<int>(index));
                    ImGui::TableNextRow();

                    ImGui::TableNextColumn();
                    ImGui::Text("%u", row.index);

                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row.kind.c_str());

                    ImGui::TableNextColumn();
                    cell_mono(ui, hex(row.address));

                    ImGui::TableNextColumn();
                    cell_mono(ui, hex(row.vtable));

                    ImGui::TableNextColumn();
                    ImGui::Text("%llu", static_cast<unsigned long long>(row.queue_count));

                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", row.items.size());

                    ImGui::TableNextColumn();
                    if (row.back_pointer_ok)
                    {
                        ImGui::TextColored(color_green, "OK");
                    }
                    else
                    {
                        ImGui::TextColored(color_amber, "%s", hex(row.back_pointer).c_str());
                    }

                    ImGui::TableNextColumn();
                    ImGui::Text("0x%X", row.dispatch_value);

                    ImGui::PopID();
                }

                ImGui::EndTable();
            }
        }

        void draw_live(NetMonitor& monitor, UiState& ui)
        {
            const std::vector<LiveEvent>& log = monitor.log();

            std::size_t inbound_count = 0;
            std::size_t outbound_count = 0;

            for (const LiveEvent& event : log)
            {
                if (event.inbound)
                {
                    ++inbound_count;
                }
                else
                {
                    ++outbound_count;
                }
            }

            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20.0f);
            ImGui::InputTextWithHint("##live_filter", "Filter event, class, target, source, or detail", ui.live_filter_text,
                IM_ARRAYSIZE(ui.live_filter_text));
            ImGui::SameLine();
            bool log_polled = monitor.polled_logging();
            if (ImGui::Checkbox("Log polled queue items", &log_polled))
            {
                monitor.set_polled_logging(log_polled);
            }
            ImGui::SameLine();
            ImGui::Checkbox("Follow newest", &ui.auto_scroll);
            ImGui::SameLine();
            if (ImGui::Button("Clear log"))
            {
                monitor.clear_log();
            }

            ImGui::RadioButton("All", &ui.live_filter, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Inbound", &ui.live_filter, 1);
            ImGui::SameLine();
            ImGui::RadioButton("Outbound", &ui.live_filter, 2);
            ImGui::SameLine();
            ImGui::TextDisabled("%zu total | %zu inbound | %zu outbound", log.size(), inbound_count,
                outbound_count);

            if (inbound_count == 0)
            {
                ImGui::TextColored(color_amber, "No inbound events yet.");
                ImGui::SameLine();
                ImGui::TextDisabled("Inbound items are transient. Hook base+0x4E24060 and call capture_inbound(item). See the last tab.");
            }

            const std::string filter = lower_ascii(ui.live_filter_text);
            std::vector<const LiveEvent*> rows;
            rows.reserve(log.size());

            for (const LiveEvent& event : log)
            {
                const bool direction_ok = ui.live_filter == 0 ||
                    (ui.live_filter == 1 && event.inbound) || (ui.live_filter == 2 && !event.inbound);

                if (!direction_ok)
                {
                    continue;
                }

                if (contains_ci(event.event_name, filter) || contains_ci(event.class_name, filter) ||
                    contains_ci(event.target_name, filter) || contains_ci(event.source, filter) ||
                    contains_ci(event.detail, filter))
                {
                    rows.push_back(&event);
                }
            }

            if (rows.empty())
            {
                if (log.empty())
                {
                    empty_state("The live log is empty. Queue rows appear when an outbound item is still in a queue at poll time. Inbound rows need the hook.");
                }
                else
                {
                    empty_state("No live events match the filter.");
                }
                return;
            }

            const ImVec2 table_size(0.0f, ImGui::GetContentRegionAvail().y);
            if (table_size.y < 40.0f)
            {
                return;
            }

            if (ImGui::BeginTable("##live", 10, table_flags, table_size))
            {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 55.0f);
                ImGui::TableSetupColumn("Age", ImGuiTableColumnFlags_WidthFixed, 68.0f);
                ImGui::TableSetupColumn("Dir", ImGuiTableColumnFlags_WidthFixed, 46.0f);
                ImGui::TableSetupColumn("Event name", ImGuiTableColumnFlags_WidthStretch, 2.2f);
                ImGui::TableSetupColumn("Target class", ImGuiTableColumnFlags_WidthFixed, 135.0f);
                ImGui::TableSetupColumn("Target name", ImGuiTableColumnFlags_WidthStretch, 1.8f);
                ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthFixed, 120.0f);
                ImGui::TableSetupColumn("Timestamp", ImGuiTableColumnFlags_WidthFixed, 110.0f);
                ImGui::TableSetupColumn("Common ID", ImGuiTableColumnFlags_WidthFixed, 105.0f);
                ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch, 2.8f);
                ImGui::TableHeadersRow();

                ImGuiListClipper clipper;
                clipper.Begin(static_cast<int>(rows.size()));

                while (clipper.Step())
                {
                    for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                    {
                        const LiveEvent& event = *rows[static_cast<std::size_t>(index)];
                        ImGui::PushID(static_cast<int>(event.sequence));
                        ImGui::TableNextRow();

                        ImGui::TableNextColumn();
                        ImGui::Text("%llu", static_cast<unsigned long long>(event.sequence));

                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", format_age(event.captured).c_str());

                        ImGui::TableNextColumn();
                        ImGui::TextColored(event.inbound ? color_orange : color_cyan, "%s", event.inbound ? "IN" : "OUT");

                        ImGui::TableNextColumn();
                        if (event.event_name.empty())
                        {
                            ImGui::TextDisabled("%s", event.inbound ? "(name not verified)" : "(unnamed)");
                        }
                        else
                        {
                            ImGui::TextUnformatted(event.event_name.c_str());
                        }

                        ImGui::TableNextColumn();
                        cell_text(event.class_name, "-");

                        ImGui::TableNextColumn();
                        cell_text(event.target_name, "-");

                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", event.source.c_str());

                        ImGui::TableNextColumn();
                        cell_mono(ui, event.timestamp != 0 ? hex(event.timestamp) : "-");

                        ImGui::TableNextColumn();
                        cell_mono(ui, event.common_id != 0 ? hex(event.common_id) : "-");

                        ImGui::TableNextColumn();
                        cell_text(event.detail, "-");

                        ImGui::PopID();
                    }
                }

                if (ui.auto_scroll)
                {
                    ImGui::SetScrollHereY(1.0f);
                }

                ImGui::EndTable();
            }
        }
    }

    void apply_style()
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(16.0f, 12.0f);
        style.FramePadding = ImVec2(10.0f, 6.0f);
        style.ItemSpacing = ImVec2(8.0f, 7.0f);
        style.ItemInnerSpacing = ImVec2(6.0f, 5.0f);
        style.ScrollbarSize = 12.0f;
        style.WindowRounding = 6.0f;
        style.ChildRounding = 6.0f;
        style.FrameRounding = 4.0f;
        style.PopupRounding = 5.0f;
        style.GrabRounding = 4.0f;
        style.TabRounding = 5.0f;
        style.WindowBorderSize = 1.0f;
        style.ChildBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.TabBarBorderSize = 1.0f;

        ImVec4* colors = style.Colors;
        colors[ImGuiCol_Text] = ImVec4(0.91f, 0.94f, 0.98f, 1.0f);
        colors[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.56f, 0.66f, 1.0f);
        colors[ImGuiCol_WindowBg] = ImVec4(0.047f, 0.055f, 0.074f, 1.0f);
        colors[ImGuiCol_ChildBg] = ImVec4(0.066f, 0.078f, 0.102f, 1.0f);
        colors[ImGuiCol_PopupBg] = ImVec4(0.070f, 0.082f, 0.108f, 0.98f);
        colors[ImGuiCol_Border] = ImVec4(0.17f, 0.21f, 0.28f, 1.0f);
        colors[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.12f, 0.155f, 1.0f);
        colors[ImGuiCol_FrameBgHovered] = ImVec4(0.14f, 0.17f, 0.22f, 1.0f);
        colors[ImGuiCol_FrameBgActive] = ImVec4(0.17f, 0.22f, 0.29f, 1.0f);
        colors[ImGuiCol_TitleBg] = ImVec4(0.047f, 0.055f, 0.074f, 1.0f);
        colors[ImGuiCol_TitleBgActive] = ImVec4(0.055f, 0.065f, 0.088f, 1.0f);
        colors[ImGuiCol_CheckMark] = ImVec4(0.35f, 0.82f, 0.86f, 1.0f);
        colors[ImGuiCol_SliderGrab] = ImVec4(0.28f, 0.66f, 0.74f, 1.0f);
        colors[ImGuiCol_SliderGrabActive] = ImVec4(0.38f, 0.82f, 0.88f, 1.0f);
        colors[ImGuiCol_Button] = ImVec4(0.13f, 0.24f, 0.31f, 1.0f);
        colors[ImGuiCol_ButtonHovered] = ImVec4(0.18f, 0.34f, 0.43f, 1.0f);
        colors[ImGuiCol_ButtonActive] = ImVec4(0.23f, 0.43f, 0.54f, 1.0f);
        colors[ImGuiCol_Header] = ImVec4(0.13f, 0.25f, 0.32f, 1.0f);
        colors[ImGuiCol_HeaderHovered] = ImVec4(0.17f, 0.33f, 0.41f, 1.0f);
        colors[ImGuiCol_HeaderActive] = ImVec4(0.21f, 0.41f, 0.51f, 1.0f);
        colors[ImGuiCol_Separator] = ImVec4(0.17f, 0.21f, 0.28f, 1.0f);
        colors[ImGuiCol_SeparatorHovered] = ImVec4(0.27f, 0.55f, 0.66f, 1.0f);
        colors[ImGuiCol_SeparatorActive] = ImVec4(0.34f, 0.72f, 0.82f, 1.0f);
        colors[ImGuiCol_ResizeGrip] = ImVec4(0.22f, 0.45f, 0.54f, 0.35f);
        colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.30f, 0.62f, 0.72f, 0.65f);
        colors[ImGuiCol_ResizeGripActive] = ImVec4(0.38f, 0.78f, 0.88f, 0.90f);
        colors[ImGuiCol_Tab] = ImVec4(0.070f, 0.086f, 0.112f, 1.0f);
        colors[ImGuiCol_TabHovered] = ImVec4(0.15f, 0.31f, 0.39f, 1.0f);
        colors[ImGuiCol_TabSelected] = ImVec4(0.13f, 0.30f, 0.38f, 1.0f);
        colors[ImGuiCol_TabSelectedOverline] = ImVec4(0.38f, 0.82f, 0.88f, 1.0f);
        colors[ImGuiCol_TabDimmed] = ImVec4(0.055f, 0.065f, 0.086f, 1.0f);
        colors[ImGuiCol_TabDimmedSelected] = ImVec4(0.10f, 0.19f, 0.25f, 1.0f);
        colors[ImGuiCol_TableHeaderBg] = ImVec4(0.085f, 0.10f, 0.13f, 1.0f);
        colors[ImGuiCol_TableBorderStrong] = ImVec4(0.17f, 0.21f, 0.28f, 1.0f);
        colors[ImGuiCol_TableBorderLight] = ImVec4(0.11f, 0.14f, 0.19f, 1.0f);
        colors[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.022f);
        colors[ImGuiCol_ScrollbarBg] = ImVec4(0.04f, 0.05f, 0.065f, 1.0f);
        colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.16f, 0.21f, 0.28f, 1.0f);
        colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.22f, 0.30f, 0.39f, 1.0f);
        colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.28f, 0.39f, 0.50f, 1.0f);
    }

    void draw_inspector(NetMonitor& monitor, UiState& ui, bool* open)
    {
        const Snapshot& snapshot = monitor.snapshot();
        const ImGuiViewport* viewport = ImGui::GetMainViewport();

        if (ui.fullscreen_window)
        {
            ImGui::SetNextWindowPos(viewport->WorkPos);
            ImGui::SetNextWindowSize(viewport->WorkSize);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        }
        else
        {
            ImGui::SetNextWindowSize(ImVec2(1180.0f, 780.0f), ImGuiCond_FirstUseEver);
        }

        ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoCollapse;

        if (ui.fullscreen_window)
        {
            window_flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
        }

        if (!ImGui::Begin("network", open, window_flags))
        {
            ImGui::End();

            if (ui.fullscreen_window)
            {
                ImGui::PopStyleVar(2);
            }

            return;
        }

        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.6f);
        ImGui::TextUnformatted("made by 1825i");
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("build %s", offsets::build);

        const bool connected = snapshot.attached && snapshot.client_ok;
        const bool version_bad = snapshot.attached && !snapshot.version_matches;
        const ImVec4 status_color = version_bad ? color_red : (!snapshot.attached ? color_red : (connected ? color_green : color_amber));
        const char* status_text = !snapshot.attached
            ? "Not connected"
            : (version_bad ? "Build mismatch" : (connected ? "Connected" : "Waiting for client"));

        ImGui::TextColored(status_color, "%s", status_text);
        ImGui::SameLine();
        ImGui::TextDisabled("| %s", snapshot.status.c_str());

        if (ImGui::Button("Connect"))
        {
            if (ui.internal_mode)
            {
                monitor.connect_self();
            }
            else
            {
                monitor.connect_external();
            }

            monitor.refresh();
        }

        ImGui::SameLine();
        if (ImGui::Button(ui.pause_refresh ? "Resume" : "Pause"))
        {
            ui.pause_refresh = !ui.pause_refresh;
        }

        ImGui::SameLine();
        if (ImGui::Button("Refresh now"))
        {
            monitor.refresh();
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        ImGui::SliderInt("Refresh", &ui.refresh_ms, 50, 1000, "%d ms", ImGuiSliderFlags_AlwaysClamp);

        ImGui::SameLine();
        if (snapshot.attached)
        {
            const std::string version = snapshot.version.empty() ? std::string("version unknown") : snapshot.version;
            ImGui::TextDisabled("PID %u | base %s | %s", snapshot.pid, hex(snapshot.base).c_str(), version.c_str());
        }
        else
        {
            ImGui::TextDisabled("PID - | base - | version -");
        }

        ImGui::Spacing();

        if (ImGui::BeginTabBar("##tabs", ImGuiTabBarFlags_FittingPolicyScroll))
        {
            if (ImGui::BeginTabItem("Overview###tab_overview"))
            {
                draw_overview(monitor, ui);
                ImGui::EndTabItem();
            }

            char label[96] = {};
          
            std::snprintf(label, sizeof(label), "Event table (%zu)###tab_entries", entry_count(snapshot));
            if (ImGui::BeginTabItem(label))
            {
                draw_event_table(monitor, ui);
                ImGui::EndTabItem();
            }

            std::snprintf(label, sizeof(label), "Outbound (%zu)###tab_outbound", snapshot.recent_outbound.size());
            if (ImGui::BeginTabItem(label))
            {
                draw_outbound(monitor, ui);
                ImGui::EndTabItem();
            }

            std::snprintf(label, sizeof(label), "Shared (%zu)###tab_shared", snapshot.recent_shared.size());
            if (ImGui::BeginTabItem(label))
            {
                draw_shared(monitor, ui);
                ImGui::EndTabItem();
            }

            std::snprintf(label, sizeof(label), "Replicators (%zu)###tab_replicators", snapshot.replicators.size());
            if (ImGui::BeginTabItem(label))
            {
                draw_replicators(monitor, ui);
                ImGui::EndTabItem();
            }

            std::snprintf(label, sizeof(label), "Live events (%zu)###tab_live", monitor.log().size());
            if (ImGui::BeginTabItem(label))
            {
                draw_live(monitor, ui);
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::End();

        if (ui.fullscreen_window)
        {
            ImGui::PopStyleVar(2);
        }
    }
}
