#include "net_monitor.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../net_offsets.hpp"

namespace net
{
    namespace
    {
        using clock_type = std::chrono::steady_clock;

        constexpr std::size_t max_queue_nodes = 1024;
        constexpr std::size_t max_event_entries = 100000;
        constexpr std::size_t max_recent_rows = 200;
        constexpr std::size_t max_pending_events = 8192;
        constexpr std::size_t max_seen_keys = 20000;
        constexpr std::size_t max_string_length = 256;

        bool plausible(const std::uint64_t address)
        {
            return address >= 0x10000 && address <= 0x7FFFFFFFFFFF && address != 0xCCCCCCCCCCCCCCCC;
        }

        std::string hex(const std::uint64_t value)
        {
            char buffer[32] = {};
            std::snprintf(buffer, sizeof(buffer), "0x%llX", static_cast<unsigned long long>(value));
            return buffer;
        }

        double elapsed_ms(const clock_type::time_point start)
        {
            return std::chrono::duration<double, std::milli>(clock_type::now() - start).count();
        }

        std::uint64_t now_ms()
        {
            return static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(clock_type::now().time_since_epoch()).count());
        }

        struct VectorInfo
        {
            std::uint64_t begin = 0;
            std::uint64_t end = 0;
            std::uint64_t capacity = 0;
            bool valid = false;
            std::string problem;
        };

        VectorInfo read_vector(const ProcessMemory& memory, const std::uint64_t address, const std::size_t stride,
            const std::size_t max_items)
        {
            VectorInfo info;
            std::uint64_t header[3] = {};
            if (!memory.read_raw(static_cast<std::uintptr_t>(address), header, sizeof(header)))
            {
                info.problem = "vector header is not readable";
                return info;
            }

            info.begin = header[0];
            info.end = header[1];
            info.capacity = header[2];

            if (info.begin == 0 && info.end == 0)
            {
                info.valid = true;
                return info;
            }

            if (!plausible(info.begin) || !plausible(info.end))
            {
                info.problem = "begin or end pointer is not plausible";
                return info;
            }

            if (info.end < info.begin)
            {
                info.problem = "end is below begin";
                return info;
            }

            if (info.capacity < info.end)
            {
                info.problem = "capacity is below end";
                return info;
            }

            const std::uint64_t bytes = info.end - info.begin;

            if (bytes % stride != 0)
            {
                info.problem = "byte size is not a multiple of the element stride";
                return info;
            }

            if (bytes / stride > max_items)
            {
                info.problem = "element count " + std::to_string(bytes / stride) + " is over the safety cap " +
                    std::to_string(max_items);
                return info;
            }

            if (bytes > 0 && !memory.readable(static_cast<std::uintptr_t>(info.begin), static_cast<std::size_t>(bytes)))
            {
                info.problem = "vector memory is not readable";
                return info;
            }

            info.valid = true;
            return info;
        }

        struct DescriptorInfo
        {
            bool valid = false;
            std::uint64_t descriptor = 0;
            std::string name;
            std::string class_name;
            std::string category;
        };

        DescriptorInfo read_descriptor_at(const ProcessMemory& memory, const std::uint64_t descriptor)
        {
            DescriptorInfo info;

            if (!plausible(descriptor) ||
                !memory.readable(static_cast<std::uintptr_t>(descriptor), offsets::event_desc_class_holder + 8))
            {
                return info;
            }

            info.descriptor = descriptor;

            const std::uint64_t name_string = memory.read<std::uint64_t>(descriptor + offsets::event_desc_name);
            if (plausible(name_string))
            {
                info.name = memory.read_string(static_cast<std::uintptr_t>(name_string), max_string_length);
            }

            const std::uint64_t category_string =
                memory.read<std::uint64_t>(descriptor + offsets::event_desc_category);
            if (plausible(category_string))
            {
                info.category = memory.read_string(static_cast<std::uintptr_t>(category_string), max_string_length);
            }

            const std::uint64_t holder = memory.read<std::uint64_t>(descriptor + offsets::event_desc_class_holder);
            if (plausible(holder))
            {
                const std::uint64_t class_string =
                    memory.read<std::uint64_t>(holder + offsets::event_desc_class_string);
                if (plausible(class_string))
                {
                    info.class_name = memory.read_string(static_cast<std::uintptr_t>(class_string), max_string_length);
                }
            }

            info.valid = !info.name.empty() || !info.class_name.empty();
            return info;
        }

        DescriptorInfo read_descriptor(const ProcessMemory& memory, const std::uint64_t entry)
        {
            if (!plausible(entry))
            {
                return DescriptorInfo{};
            }

            return read_descriptor_at(memory, memory.read<std::uint64_t>(entry + offsets::event_entry_descriptor));
        }

        EventTableStatus scan_event_table(const ProcessMemory& memory, const std::uint64_t mega,
            std::vector<EventEntryRow>& rows)
        {
            rows.clear();

            EventTableStatus status;
            const VectorInfo vector = read_vector(memory, mega + offsets::mega_event_table,
                static_cast<std::size_t>(offsets::event_entry_size), max_event_entries);

            status.begin = vector.begin;
            status.end = vector.end;
            status.capacity = vector.capacity;
            status.valid = vector.valid;

            if (!vector.valid)
            {
                status.message = "ET vector check fail" + vector.problem;
                return status;
            }

            const std::uint64_t bytes = vector.end - vector.begin;
            if (bytes == 0)
            {
                status.message = "et vector is empty";
                return status;
            }

            std::vector<unsigned char> buffer(static_cast<std::size_t>(bytes));
            if (!memory.read_raw(static_cast<std::uintptr_t>(vector.begin), buffer.data(), buffer.size()))
            {
                status.valid = false;
                status.message = "The event table memory is not readable.";
                return status;
            }

            std::unordered_map<std::uint64_t, DescriptorInfo> descriptors;

            for (std::size_t offset = 0; offset + offsets::event_entry_size <= buffer.size();
                 offset += static_cast<std::size_t>(offsets::event_entry_size))
            {
                std::uint64_t index = 0;
                std::uint64_t descriptor = 0;
                std::memcpy(&index, buffer.data() + offset + offsets::event_entry_index, sizeof(index));
                std::memcpy(&descriptor, buffer.data() + offset + offsets::event_entry_descriptor,
                    sizeof(descriptor));

                if (!plausible(descriptor))
                {
                    continue;
                }

                auto found = descriptors.find(descriptor);
                if (found == descriptors.end())
                {
                    found = descriptors.emplace(descriptor, read_descriptor_at(memory, descriptor)).first;
                }

                const DescriptorInfo& info = found->second;
                if (!info.valid)
                {
                    continue;
                }

                EventEntryRow row;
                row.address = vector.begin + offset;
                row.index = index;
                row.descriptor = info.descriptor;
                row.name = info.name;
                row.class_name = info.class_name;
                row.category = info.category;
                rows.push_back(std::move(row));
            }

            if (rows.empty())
            {
                status.message = "The event table has entries, but none has a readable event descriptor.";
            }

            return status;
        }

        bool read_outbound(const ProcessMemory& memory, const ReplicatorRow& replicator, const std::uint64_t item,
            const std::uint64_t* block, OutboundRow& row)
        {
            if (block[offsets::outbound_replicator / 8] != replicator.address)
            {
                return false;
            }

            const std::uint64_t timestamp = block[offsets::outbound_timestamp / 8];
            const std::uint64_t entry = block[offsets::outbound_entry / 8];

            if (timestamp == 0 || !plausible(entry))
            {
                return false;
            }

            const DescriptorInfo descriptor = read_descriptor(memory, entry);
            if (!descriptor.valid)
            {
                return false;
            }

            row = OutboundRow{};
            row.item = item;
            row.replicator = replicator.address;
            row.replicator_index = replicator.index;
            row.replicator_kind = replicator.kind;
            row.common_id = block[offsets::outbound_common_id / 8];
            row.timestamp = timestamp;
            row.target = block[offsets::outbound_target / 8];
            row.event_object = block[offsets::outbound_event_object / 8];
            row.entry = entry;
            row.args = block[offsets::outbound_args / 8];
            row.event_name = descriptor.name;

            if (plausible(row.target))
            {
                row.class_name = memory.read_instance_class(static_cast<std::uintptr_t>(row.target));
                row.target_name = memory.read_instance_name(static_cast<std::uintptr_t>(row.target));
            }

            row.seen = clock_type::now();
            return true;
        }

        std::vector<ReplicatorRow> scan_replicators(const ProcessMemory& memory, const std::uint64_t base,
            const std::uint64_t mega, std::vector<OutboundRow>& outbound, std::string& problem)
        {
            std::vector<ReplicatorRow> rows;
            outbound.clear();
            problem.clear();

            const VectorInfo vector = read_vector(memory, mega + offsets::mega_replicators, 8, 1024);

            if (!vector.valid)
            {
                problem = "bro another check failed" + vector.problem + ".";
                return rows;
            }

            for (std::uint64_t slot = vector.begin; slot + 8 <= vector.end; slot += 8)
            {
                const std::uint64_t address = memory.read<std::uint64_t>(slot);

                if (!plausible(address))
                {
                    continue;
                }

                const std::uint64_t vtable = memory.read<std::uint64_t>(address);
                std::string kind;

                if (vtable == base + offsets::replicator_vtable)
                {
                    kind = "Replicator";
                }
                else if (vtable == base + offsets::client_replicator_vtable)
                {
                    kind = "ClientReplicator";
                }
                else
                {
                    continue;
                }

                ReplicatorRow row;
                row.address = address;
                row.vtable = vtable;
                row.kind = std::move(kind);
                row.index = memory.read<std::uint32_t>(address + offsets::replicator_index);
                row.back_pointer = memory.read<std::uint64_t>(address + offsets::replicator_mega);
                row.back_pointer_ok = row.back_pointer == mega;
                row.dispatch_value = memory.read<std::uint32_t>(address + offsets::replicator_dispatch_dword);
                row.queue_count = memory.read<std::uint64_t>(address + offsets::replicator_queue_count);

                const std::uint64_t sentinel = address + offsets::replicator_queue_sentinel;
                std::uint64_t node = memory.read<std::uint64_t>(sentinel);
                std::size_t guard = 0;

                while (node != sentinel && plausible(node) && guard++ < max_queue_nodes)
                {
                    const std::uint64_t item = node - 8;

                    if (!plausible(item))
                    {
                        break;
                    }

                    std::uint64_t block[14] = {};
                    if (!memory.read_raw(static_cast<std::uintptr_t>(item), block, sizeof(block)))
                    {
                        break;
                    }

                    if (block[0] == base + offsets::event_item_vtable)
                    {
                        OutboundRow out;
                        if (read_outbound(memory, row, item, block, out))
                        {
                            row.items.push_back(out);
                            outbound.push_back(out);
                        }
                    }

                    const std::uint64_t next = block[1]; // item+8 is the list node node+0 is next
                    if (next == 0 || next == node)
                    {
                        break;
                    }

                    node = next;
                }

                rows.push_back(std::move(row));
            }

            if (rows.empty())
            {
                problem = vector.begin == vector.end
                    ? "the client replicator doesnt exist"
                    : "not a valid vtable??";
            }

            return rows;
        }

        std::vector<SharedRow> scan_shared(const ProcessMemory& memory, const std::uint64_t base,
            const std::uint64_t mega, std::string& problem)
        {
            std::vector<SharedRow> rows;
            problem.clear();

            const std::uint64_t addresses[2] = {
                mega + offsets::mega_shared0,
                mega + offsets::mega_shared1,
            };

            for (int queue = 0; queue < 2; ++queue)
            {
                const VectorInfo vector = read_vector(memory, addresses[queue], 8, 1024);

                if (!vector.valid)
                {
                    if (!problem.empty())
                    {
                        problem += " ";
                    }

                    problem += "shared queue " + std::to_string(queue) + " bro i swear: " + vector.problem + ".";
                    continue;
                }

                for (std::uint64_t slot = vector.begin; slot + 8 <= vector.end; slot += 8)
                {
                    const std::uint64_t item = memory.read<std::uint64_t>(slot);

                    if (!plausible(item))
                    {
                        continue;
                    }

                    std::uint64_t block[25] = {};
                    if (!memory.read_raw(static_cast<std::uintptr_t>(item), block, sizeof(block)) ||
                        block[0] != base + offsets::shared_item_vtable)
                    {
                        continue;
                    }

                    const std::uint64_t entry = block[offsets::shared_entry / 8];
                    const DescriptorInfo descriptor = read_descriptor(memory, entry);
                    if (!descriptor.valid)
                    {
                        continue;
                    }

                    SharedRow row;
                    row.queue = queue;
                    row.item = item;
                    row.target = block[offsets::shared_target / 8];
                    row.event_object = block[offsets::shared_event_object / 8];
                    row.entry = entry;
                    row.args_begin = block[offsets::shared_args_begin / 8];
                    row.args_end = block[offsets::shared_args_end / 8];
                    row.event_name = descriptor.name;

                    if (plausible(row.target))
                    {
                        row.class_name = memory.read_instance_class(static_cast<std::uintptr_t>(row.target));
                        row.target_name = memory.read_instance_name(static_cast<std::uintptr_t>(row.target));
                    }

                    row.seen = clock_type::now();
                    rows.push_back(std::move(row));
                }
            }

            return rows;
        }

        std::uint64_t find_client(const ProcessMemory& memory, const std::uint64_t base)
        {
            const std::uint64_t client_vtable = base + offsets::client_vtable;
            const std::uint64_t mega_vtable = base + offsets::mega_vtable;

            for (const std::uintptr_t candidate : memory.find_qwords(client_vtable, true, 256))
            {
                const auto address = static_cast<std::uint64_t>(candidate);

                if (!plausible(address))
                {
                    continue;
                }

                if (memory.read<std::uint64_t>(candidate) != client_vtable)
                {
                    continue;
                }

                if (memory.read<std::uint64_t>(candidate + offsets::client_mega) != mega_vtable)
                {
                    continue;
                }

                return address;
            }

            return 0;
        }

        std::string outbound_key(const OutboundRow& row)
        {
            return "out|" + hex(row.item) + "|" + hex(row.timestamp) + "|" + hex(row.common_id) + "|" + hex(row.entry);
        }

        std::string shared_key(const SharedRow& row)
        {
            return "shared|" + hex(row.item) + "|" + hex(row.entry) + "|" + hex(row.args_begin) + "|" +
                hex(row.event_object);
        }

        LiveEvent outbound_event(const OutboundRow& row)
        {
            LiveEvent event;
            event.inbound = false;
            event.source = "queue";
            event.event_name = row.event_name;
            event.class_name = row.class_name;
            event.target_name = row.target_name;
            event.detail = "args " + hex(row.args) + " | entry " + hex(row.entry) + " | event object " +
                hex(row.event_object);
            event.dedup_key = outbound_key(row);
            event.item = row.item;
            event.replicator = row.replicator;
            event.target = row.target;
            event.descriptor = row.entry;
            event.timestamp = row.timestamp;
            event.common_id = row.common_id;
            event.args = row.args;
            event.captured = row.seen.time_since_epoch().count() != 0 ? row.seen : clock_type::now();
            return event;
        }

        LiveEvent shared_event(const SharedRow& row)
        {
            LiveEvent event;
            event.inbound = false;
            event.source = "shared queue " + std::to_string(row.queue);
            event.event_name = row.event_name;
            event.class_name = row.class_name;
            event.target_name = row.target_name;
            event.args_span = row.args_end > row.args_begin ? row.args_end - row.args_begin : 0;
            event.detail = "args " + hex(row.args_begin) + ".." + hex(row.args_end) + " (" +
                std::to_string(event.args_span) + " bytes) | event object " + hex(row.event_object);
            event.dedup_key = shared_key(row);
            event.item = row.item;
            event.target = row.target;
            event.descriptor = row.entry;
            event.args = row.args_begin;
            event.captured = row.seen.time_since_epoch().count() != 0 ? row.seen : clock_type::now();
            return event;
        }
    }

    bool NetMonitor::connect_external(const std::wstring& process_name)
    {
        disconnect();

        if (!memory_.attach_external(process_name))
        {
            snapshot_.status = "run roblox as the same level";
            return false;
        }

        self_mode_ = false;
        snapshot_ = Snapshot{};
        snapshot_.attached = true;
        snapshot_.self_mode = false;
        snapshot_.pid = memory_.pid();
        snapshot_.base = memory_.base();
        snapshot_.module_size = memory_.module_size();
        snapshot_.version = memory_.version();
        snapshot_.version_matches = snapshot_.version.empty() || snapshot_.version == offsets::build;
        snapshot_.status = "chain";
        return true;
    }

    bool NetMonitor::connect_self(const std::wstring& module_name)
    {
        disconnect();

        if (!memory_.attach_self(module_name))
        {
            snapshot_.status = "couldnt find roblox";
            return false;
        }

        self_mode_ = true;
        snapshot_ = Snapshot{};
        snapshot_.attached = true;
        snapshot_.self_mode = true;
        snapshot_.pid = memory_.pid();
        snapshot_.base = memory_.base();
        snapshot_.module_size = memory_.module_size();
        snapshot_.version = memory_.version();
        snapshot_.version_matches = snapshot_.version.empty() || snapshot_.version == offsets::build;
        snapshot_.status = "Reading the replication chain inside RobloxPlayerBeta.exe.";
        return true;
    }

    void NetMonitor::disconnect()
    {
        memory_.detach();
        self_mode_ = false;
        active_client_.store(0, std::memory_order_release);
        last_scan_ms_ = 0;
        client_ = 0;
        entry_cache_valid_ = false;
        entry_cache_.reset();
        clear_recent();
        snapshot_ = Snapshot{};
        snapshot_.status = "Start RobloxPlayerBeta, then press Connect.";

        std::lock_guard<std::mutex> lock(mutex_);
        pending_.clear();
        seen_.clear();
    }

    void NetMonitor::clear_log()
    {
        log_.clear();
    }

    void NetMonitor::enqueue_event(LiveEvent event, const bool unique, const bool respect_polled_flag)
    {
        if (respect_polled_flag && !polled_logging_.load(std::memory_order_relaxed))
        {
            return;
        }

        if (event.captured.time_since_epoch().count() == 0)
        {
            event.captured = clock_type::now();
        }

        std::lock_guard<std::mutex> lock(mutex_);

        if (unique)
        {
            const auto inserted = seen_.insert(event.dedup_key);
            if (!inserted.second)
            {
                return;
            }

            if (seen_.size() > max_seen_keys)
            {
                seen_.clear();
            }
        }

        if (pending_.size() >= max_pending_events)
        {
            pending_.erase(pending_.begin(),
                pending_.begin() + static_cast<std::ptrdiff_t>(pending_.size() - max_pending_events + 1));
        }

        pending_.push_back(std::move(event));
    }

    void NetMonitor::drain_events()
    {
        std::vector<LiveEvent> taken;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            taken.swap(pending_);
        }

        if (taken.empty())
        {
            return;
        }

        for (LiveEvent& event : taken)
        {
            event.sequence = ++next_sequence_;
            log_.push_back(std::move(event));
        }

        if (log_.size() > max_log_)
        {
            log_.erase(log_.begin(),
                log_.begin() + static_cast<std::ptrdiff_t>(log_.size() - max_log_));
        }
    }

    void NetMonitor::update_recent()
    {
        const auto now = clock_type::now();
        const auto window = std::chrono::seconds(recent_window_seconds);

        auto same_outbound = [](const OutboundRow& left, const OutboundRow& right)
        {
            return left.item == right.item && left.timestamp == right.timestamp &&
                left.common_id == right.common_id && left.entry == right.entry;
        };

        auto same_shared = [](const SharedRow& left, const SharedRow& right)
        {
            return left.queue == right.queue && left.item == right.item && left.entry == right.entry &&
                left.args_begin == right.args_begin && left.event_object == right.event_object;
        };

        std::vector<OutboundRow> outbound = snapshot_.outbound;
        for (const OutboundRow& old : recent_outbound_)
        {
            if (now - old.seen > window)
            {
                continue;
            }

            const bool present = std::any_of(snapshot_.outbound.begin(), snapshot_.outbound.end(),
                [&](const OutboundRow& current) { return same_outbound(current, old); });
            if (!present)
            {
                outbound.push_back(old);
            }
        }

        if (outbound.size() > max_recent_rows)
        {
            outbound.resize(max_recent_rows);
        }

        recent_outbound_ = std::move(outbound);

        std::vector<SharedRow> shared = snapshot_.shared;
        for (const SharedRow& old : recent_shared_)
        {
            if (now - old.seen > window)
            {
                continue;
            }

            const bool present = std::any_of(snapshot_.shared.begin(), snapshot_.shared.end(),
                [&](const SharedRow& current) { return same_shared(current, old); });
            if (!present)
            {
                shared.push_back(old);
            }
        }

        if (shared.size() > max_recent_rows)
        {
            shared.resize(max_recent_rows);
        }

        recent_shared_ = std::move(shared);
    }

    void NetMonitor::refresh()
    {
        const clock_type::time_point started = clock_type::now();

        if (!memory_.attached())
        {
            snapshot_.attached = false;
            snapshot_.client_ok = false;

            if (snapshot_.status.empty())
            {
                snapshot_.status = "start roblox";
            }

            drain_events();
            return;
        }

        if (!memory_.alive())
        {
            memory_.detach();
            self_mode_ = false;
            active_client_.store(0, std::memory_order_release);
            last_scan_ms_ = 0;
            snapshot_ = Snapshot{};
            snapshot_.status = "Roblox closed. Start the game, then press Connect.";
            drain_events();
            return;
        }

        const std::uint64_t base = memory_.base();
        const std::uint64_t time_now = now_ms();
        const std::string version = memory_.version();


        if (!version.empty() && version != offsets::build)
        {
            client_ = 0;
            active_client_.store(0, std::memory_order_release);
            clear_recent();
            snapshot_ = Snapshot{};
            snapshot_.attached = true;
            snapshot_.self_mode = self_mode_;
            snapshot_.pid = memory_.pid();
            snapshot_.base = base;
            snapshot_.module_size = memory_.module_size();
            snapshot_.version = version;
            snapshot_.version_matches = false;
            snapshot_.status = "wrong version, current version:" + std::string(offsets::build) +
                ", but client gives " + version + " so we drained it";
            snapshot_.last_refresh_ms = elapsed_ms(started);
            snapshot_.updated = clock_type::now();
            drain_events();
            return;
        }

        const std::uint64_t client_vtable = base + offsets::client_vtable;
        const std::uint64_t mega_vtable = base + offsets::mega_vtable;

        auto client_valid = [&](const std::uint64_t candidate)
        {
            return plausible(candidate) &&
                memory_.read<std::uint64_t>(candidate) == client_vtable &&
                memory_.read<std::uint64_t>(candidate + offsets::client_mega) == mega_vtable;
        };

        if (!client_valid(client_))
        {
            client_ = 0;
            active_client_.store(0, std::memory_order_release);

            if (last_scan_ms_ == 0 || time_now - last_scan_ms_ >= 2000)
            {
                last_scan_ms_ = time_now;
                client_ = find_client(memory_, base);
                active_client_.store(client_, std::memory_order_release);
            }
        }

        const std::uint64_t previous_poll_count = snapshot_.poll_count;

        snapshot_ = Snapshot{};
        snapshot_.attached = true;
        snapshot_.self_mode = self_mode_;
        snapshot_.pid = memory_.pid();
        snapshot_.base = base;
        snapshot_.module_size = memory_.module_size();
        snapshot_.version = version;
        snapshot_.version_matches = true;
        snapshot_.poll_count = previous_poll_count;

        if (client_ == 0)
        {
            clear_recent();
            snapshot_.status = "Network::Client wasnt found";
            snapshot_.last_refresh_ms = elapsed_ms(started);
            snapshot_.updated = clock_type::now();
            drain_events();
            return;
        }

        const std::uint64_t mega = client_ + offsets::client_mega;

        snapshot_.client = client_;
        snapshot_.mega = mega;
        snapshot_.client_ok = true;
        snapshot_.common_id = memory_.read<std::uint64_t>(mega + offsets::mega_common_id);
        snapshot_.mega_vector_begin = memory_.read<std::uint64_t>(mega + offsets::mega_replicators);
        snapshot_.mega_vector_end = memory_.read<std::uint64_t>(mega + offsets::mega_replicators + 8);
        snapshot_.client_vector_begin = memory_.read<std::uint64_t>(client_ + offsets::client_replicators);
        snapshot_.client_vector_end = memory_.read<std::uint64_t>(client_ + offsets::client_replicators + 8);
        snapshot_.mirror_ok = snapshot_.client_vector_begin == snapshot_.mega_vector_begin &&
            snapshot_.client_vector_end == snapshot_.mega_vector_end;
        snapshot_.mega_shared0_begin = memory_.read<std::uint64_t>(mega + offsets::mega_shared0);
        snapshot_.mega_shared1_begin = memory_.read<std::uint64_t>(mega + offsets::mega_shared1);
        snapshot_.shared_mirror_ok =
            memory_.read<std::uint64_t>(client_ + offsets::client_shared0) == snapshot_.mega_shared0_begin &&
            memory_.read<std::uint64_t>(client_ + offsets::client_shared1) == snapshot_.mega_shared1_begin;

        std::uint64_t table_header[3] = {};
        memory_.read_raw(static_cast<std::uintptr_t>(mega + offsets::mega_event_table), table_header,
            sizeof(table_header));
        const std::uint64_t table_begin = table_header[0];
        const std::uint64_t table_end = table_header[1];
        const std::uint64_t table_capacity = table_header[2];
        const bool use_cache = entry_cache_valid_ && table_begin == entry_cache_begin_ &&
            table_end == entry_cache_end_ && table_capacity == entry_cache_capacity_ &&
            time_now - entry_cache_time_ < 5000;

        if (!use_cache)
        {
            auto entries = std::make_shared<std::vector<EventEntryRow>>();
            entry_cache_status_ = scan_event_table(memory_, mega, *entries);
            entry_cache_ = std::move(entries);
            entry_cache_begin_ = table_begin;
            entry_cache_end_ = table_end;
            entry_cache_capacity_ = table_capacity;
            entry_cache_time_ = time_now;
            entry_cache_valid_ = true;
        }

        snapshot_.table = entry_cache_status_;
        snapshot_.entries = entry_cache_;
        snapshot_.replicators = scan_replicators(memory_, base, mega, snapshot_.outbound, snapshot_.replicators_message);
        snapshot_.shared = scan_shared(memory_, base, mega, snapshot_.shared_message);
        update_recent();
        snapshot_.recent_outbound = recent_outbound_;
        snapshot_.recent_shared = recent_shared_;

        if (polled_logging_.load(std::memory_order_relaxed))
        {
            for (const OutboundRow& row : snapshot_.outbound)
            {
                enqueue_event(outbound_event(row), true, false);
            }

            for (const SharedRow& row : snapshot_.shared)
            {
                enqueue_event(shared_event(row), true, false);
            }
        }

        snapshot_.status = "Reading the replication chain.";
        snapshot_.poll_count++;
        snapshot_.last_refresh_ms = elapsed_ms(started);
        snapshot_.updated = clock_type::now();
        drain_events();
    }

    void NetMonitor::capture_inbound(const std::uint64_t item)
    {
        if (!memory_.attached() || !plausible(item))
        {
            return;
        }

        const std::uint64_t base = memory_.base();

        if (memory_.read<std::uint64_t>(item) != base + offsets::deserialized_item_vtable)
        {
            return;
        }

        const std::uint32_t type = memory_.read<std::uint32_t>(item + offsets::inbound_type);
        if (type != 7)
        {
            return;
        }

        const std::uint32_t flag = memory_.read<std::uint32_t>(item + offsets::inbound_flag);
        const std::uint64_t timestamp = memory_.read<std::uint64_t>(item + offsets::inbound_timestamp);
        const std::uint64_t target = memory_.read<std::uint64_t>(item + offsets::inbound_target);
        const std::uint64_t descriptor = memory_.read<std::uint64_t>(item + offsets::inbound_descriptor);
        const std::uint64_t args_begin = memory_.read<std::uint64_t>(item + offsets::inbound_args_begin);
        const std::uint64_t args_end = memory_.read<std::uint64_t>(item + offsets::inbound_args_end);
        const std::uint64_t args_capacity = memory_.read<std::uint64_t>(item + offsets::inbound_args_cap);
        const std::uint32_t dword0 = memory_.read<std::uint32_t>(item + offsets::inbound_dword0);
        const std::uint32_t dword1 = memory_.read<std::uint32_t>(item + offsets::inbound_dword1);

        LiveEvent event;
        event.inbound = true;
        event.source = "hook:deserialize";
        event.item = item;
        event.target = target;
        event.descriptor = descriptor;
        event.timestamp = timestamp;
        event.args = args_begin;
        event.args_span = args_end > args_begin ? args_end - args_begin : 0;
        event.class_name = memory_.read_instance_class(static_cast<std::uintptr_t>(target));
        event.target_name = memory_.read_instance_name(static_cast<std::uintptr_t>(target));
        event.detail = "descriptor " + hex(descriptor) + " | args " + hex(args_begin) + ".." + hex(args_end) +
            " (" + std::to_string(event.args_span) + " bytes, cap " + hex(args_capacity) + ") | dwords " +
            hex(dword0) + ", " + hex(dword1) + " | type " + std::to_string(type) + ", flag " +
            std::to_string(flag);
        event.captured = clock_type::now();

        enqueue_event(std::move(event), false, false);
    }

    void NetMonitor::poll_queues_now()
    {
        if (!memory_.attached())
        {
            return;
        }

        const std::uint64_t client = active_client_.load(std::memory_order_acquire);
        if (client == 0)
        {
            return;
        }

        const std::uint64_t base = memory_.base();
        const std::uint64_t mega = client + offsets::client_mega;

        std::vector<OutboundRow> outbound;
        std::string ignored;
        (void)scan_replicators(memory_, base, mega, outbound, ignored);
        const std::vector<SharedRow> shared = scan_shared(memory_, base, mega, ignored);

        for (const OutboundRow& row : outbound)
        {
            enqueue_event(outbound_event(row), true, false);
        }

        for (const SharedRow& row : shared)
        {
            enqueue_event(shared_event(row), true, false);
        }
    }
}
