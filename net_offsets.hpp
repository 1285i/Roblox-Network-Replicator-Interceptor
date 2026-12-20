#pragma once

#include <cstdint>

// dumped by zync

namespace net::offsets
{
    inline constexpr const char* build = "0.751.0.7511602";

    // Vtables
    inline constexpr std::uint64_t client_vtable = 0x7670720;
    inline constexpr std::uint64_t mega_vtable = 0x766EAE0;
    inline constexpr std::uint64_t client_replicator_vtable = 0x766DE10;
    inline constexpr std::uint64_t replicator_vtable = 0x766CC88;
    inline constexpr std::uint64_t event_item_vtable = 0x7672C90;
    inline constexpr std::uint64_t shared_item_vtable = 0x7671F38;
    inline constexpr std::uint64_t deserialized_item_vtable = 0x7672CE0;

    // Functions
    inline constexpr std::uint64_t fn_queue_push = 0x4DB60A0;
    inline constexpr std::uint64_t fn_shared_push = 0x4CB81B0;
    inline constexpr std::uint64_t fn_builder = 0x4C90F80;
    inline constexpr std::uint64_t fn_deserialize = 0x4E24060;
    inline constexpr std::uint64_t fn_inbound_process = 0x4E223E0;
    inline constexpr std::uint64_t fn_dispatch_remote_event = 0x405E980;
    inline constexpr std::uint64_t fn_dispatch_remote_function = 0x405D500;
    inline constexpr std::uint64_t fn_dispatch_unreliable_remote_event = 0x3FE61A0;
    inline constexpr std::uint64_t fn_failure_branch = 0x4C21E10;

    // Network::Client
    inline constexpr std::uint64_t client_mega = 0x280;
    inline constexpr std::uint64_t client_replicators = 0xA40;
    inline constexpr std::uint64_t client_shared0 = 0xAC0;
    inline constexpr std::uint64_t client_shared1 = 0xAD8;

    // Network::MegaReplicator
    inline constexpr std::uint64_t mega_event_table = 0x5F0;
    inline constexpr std::uint64_t mega_replicators = 0x7C0;
    inline constexpr std::uint64_t mega_shared0 = 0x840;
    inline constexpr std::uint64_t mega_shared1 = 0x858;
    inline constexpr std::uint64_t mega_common_id = 0x870;

    inline constexpr std::uint64_t event_entry_size = 40;
    inline constexpr std::uint64_t event_entry_index = 0x00;
    inline constexpr std::uint64_t event_entry_descriptor = 0x20;

    // descriptor+0x08 -> std::string event name
    // descriptor+0x28 -> std::string category
    // descriptor+0x30 -> holder; holder+0x08 -> std::string class name
    inline constexpr std::uint64_t event_desc_name = 0x08;
    inline constexpr std::uint64_t event_desc_category = 0x28;
    inline constexpr std::uint64_t event_desc_class_holder = 0x30;
    inline constexpr std::uint64_t event_desc_class_string = 0x08;

    inline constexpr std::uint64_t replicator_index = 0x2B38;
    inline constexpr std::uint64_t replicator_mega = 0x3B58;
    inline constexpr std::uint64_t replicator_queue_count = 0x3BE8;
    inline constexpr std::uint64_t replicator_queue_sentinel = 0x3BF0;
    inline constexpr std::uint64_t replicator_dispatch_dword = 0xF8;

    // Outbound EventInvocationItem
    inline constexpr std::uint64_t outbound_replicator = 0x18;
    inline constexpr std::uint64_t outbound_common_id = 0x20;
    inline constexpr std::uint64_t outbound_timestamp = 0x30;
    inline constexpr std::uint64_t outbound_target = 0x40;
    inline constexpr std::uint64_t outbound_event_object = 0x50;
    inline constexpr std::uint64_t outbound_entry = 0x58;
    inline constexpr std::uint64_t outbound_args = 0x60;

    // Shared outbound SharedEventInvocationItem
    inline constexpr std::uint64_t shared_target = 0x88; // shared_ptr<Instance> raw pointer
    inline constexpr std::uint64_t shared_event_object = 0x98;
    inline constexpr std::uint64_t shared_args_begin = 0xA0;
    inline constexpr std::uint64_t shared_args_end = 0xA8;
    inline constexpr std::uint64_t shared_args_cap = 0xB0;
    inline constexpr std::uint64_t shared_entry = 0xB8;

    // Inbound DeserializedEventInvocationItem
    inline constexpr std::uint64_t inbound_type = 0x08;
    inline constexpr std::uint64_t inbound_flag = 0x0C;
    inline constexpr std::uint64_t inbound_timestamp = 0x18;
    inline constexpr std::uint64_t inbound_target = 0x20;
    inline constexpr std::uint64_t inbound_target_control = 0x28;
    inline constexpr std::uint64_t inbound_descriptor = 0x30;
    inline constexpr std::uint64_t inbound_args_begin = 0x38;
    inline constexpr std::uint64_t inbound_args_end = 0x40;
    inline constexpr std::uint64_t inbound_args_cap = 0x48;
    inline constexpr std::uint64_t inbound_dword0 = 0x50;
    inline constexpr std::uint64_t inbound_dword1 = 0x54;

    inline constexpr std::uint64_t instance_class = 0x08;
    inline constexpr std::uint64_t instance_name = 0x68;

    // MSVC
    inline constexpr std::uint64_t string_length = 0x10;
    inline constexpr std::uint64_t string_capacity = 0x18;
    inline constexpr std::uint64_t string_small_capacity = 0x10;
}
