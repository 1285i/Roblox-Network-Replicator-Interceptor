#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "../process_memory.hpp"

namespace net
{
    inline constexpr int recent_window_seconds = 10;

    struct EventEntryRow
    {
        std::uint64_t address = 0;
        std::uint64_t index = 0;
        std::uint64_t descriptor = 0;
        std::string name;
        std::string class_name;
        std::string category;
    };

    struct OutboundRow
    {
        std::uint64_t item = 0;
        std::uint64_t replicator = 0;
        std::uint64_t entry = 0;
        std::uint64_t target = 0;
        std::uint64_t event_object = 0;
        std::uint64_t args = 0;
        std::uint64_t timestamp = 0;
        std::uint64_t common_id = 0;
        std::uint32_t replicator_index = 0;
        std::string replicator_kind;
        std::string event_name;
        std::string class_name;
        std::string target_name;
        std::chrono::steady_clock::time_point seen{};
    };

    struct SharedRow
    {
        int queue = 0;
        std::uint64_t item = 0;
        std::uint64_t entry = 0;
        std::uint64_t target = 0;
        std::uint64_t event_object = 0;
        std::uint64_t args_begin = 0;
        std::uint64_t args_end = 0;
        std::string event_name;
        std::string class_name;
        std::string target_name;
        std::chrono::steady_clock::time_point seen{};
    };

    struct ReplicatorRow
    {
        std::uint64_t address = 0;
        std::uint64_t vtable = 0;
        std::uint64_t back_pointer = 0;
        std::uint64_t queue_count = 0;
        std::uint32_t index = 0;
        std::uint32_t dispatch_value = 0;
        bool back_pointer_ok = false;
        std::string kind;
        std::vector<OutboundRow> items;
    };

    struct EventTableStatus
    {
        bool valid = false;
        std::uint64_t begin = 0;
        std::uint64_t end = 0;
        std::uint64_t capacity = 0;
        std::string message;
    };

    struct LiveEvent
    {
        std::uint64_t sequence = 0;
        bool inbound = false;
        std::string source;
        std::string event_name;
        std::string class_name;
        std::string target_name;
        std::string detail;
        std::string dedup_key;
        std::uint64_t item = 0;
        std::uint64_t replicator = 0;
        std::uint64_t target = 0;
        std::uint64_t descriptor = 0;
        std::uint64_t timestamp = 0;
        std::uint64_t common_id = 0;
        std::uint64_t args = 0;
        std::uint64_t args_span = 0;
        std::chrono::steady_clock::time_point captured{};
    };

    struct Snapshot
    {
        bool attached = false;
        bool self_mode = false;
        bool client_ok = false;
        bool version_matches = true;
        bool mirror_ok = false;
        bool shared_mirror_ok = false;
        std::string version;
        std::string status;
        std::string replicators_message;
        std::string shared_message;
        std::uint32_t pid = 0;
        std::uint64_t base = 0;
        std::size_t module_size = 0;
        std::uint64_t client = 0;
        std::uint64_t mega = 0;
        std::uint64_t common_id = 0;
        std::uint64_t client_vector_begin = 0;
        std::uint64_t client_vector_end = 0;
        std::uint64_t mega_vector_begin = 0;
        std::uint64_t mega_vector_end = 0;
        std::uint64_t mega_shared0_begin = 0;
        std::uint64_t mega_shared1_begin = 0;
        EventTableStatus table;
        std::shared_ptr<const std::vector<EventEntryRow>> entries;
        std::vector<ReplicatorRow> replicators;
        std::vector<OutboundRow> outbound;
        std::vector<SharedRow> shared;
        std::vector<OutboundRow> recent_outbound;
        std::vector<SharedRow> recent_shared;
        std::uint64_t poll_count = 0;
        double last_refresh_ms = 0.0;
        std::chrono::steady_clock::time_point updated{};
    };

    class NetMonitor
    {
    public:
        NetMonitor() = default;
        ~NetMonitor() = default;

        bool connect_external(const std::wstring& process_name = L"RobloxPlayerBeta.exe");
        bool connect_self(const std::wstring& module_name = L"RobloxPlayerBeta.exe");
        void disconnect();

        bool attached() const { return memory_.attached(); }
        std::uint64_t base() const { return memory_.base(); }
        std::uint64_t read_u64(std::uint64_t address) const { return memory_.read<std::uint64_t>(address); }

        void refresh();
        void drain_events();

        void capture_inbound(std::uint64_t item);
        void poll_queues_now();

        void clear_log();
        void set_polled_logging(bool enabled) { polled_logging_.store(enabled, std::memory_order_relaxed); }
        bool polled_logging() const { return polled_logging_.load(std::memory_order_relaxed); }

        const Snapshot& snapshot() const { return snapshot_; }
        const std::vector<LiveEvent>& log() const { return log_; }

    private:
        void enqueue_event(LiveEvent event, bool unique, bool respect_polled_flag);
        void update_recent();
        void clear_recent() { recent_outbound_.clear(); recent_shared_.clear(); }

        ProcessMemory memory_;
        Snapshot snapshot_;
        std::vector<LiveEvent> log_;
        std::vector<LiveEvent> pending_;
        std::unordered_set<std::string> seen_;
        mutable std::mutex mutex_;
        std::atomic<bool> polled_logging_{ true };
        std::atomic<std::uint64_t> active_client_{ 0 };
        std::size_t max_log_ = 5000;
        std::vector<OutboundRow> recent_outbound_;
        std::vector<SharedRow> recent_shared_;
        std::shared_ptr<const std::vector<EventEntryRow>> entry_cache_;
        EventTableStatus entry_cache_status_;
        std::uint64_t entry_cache_begin_ = 0;
        std::uint64_t entry_cache_end_ = 0;
        std::uint64_t entry_cache_capacity_ = 0;
        std::uint64_t entry_cache_time_ = 0;
        bool entry_cache_valid_ = false;
        std::uint64_t next_sequence_ = 0;
        std::uint64_t last_scan_ms_ = 0;
        std::uint64_t client_ = 0;
        bool self_mode_ = false;
    };
}
