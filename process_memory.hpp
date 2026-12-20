#pragma once

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace net
{
    class ProcessMemory
    {
    public:
        ProcessMemory() = default;
        ~ProcessMemory();

        ProcessMemory(const ProcessMemory&) = delete;
        ProcessMemory& operator=(const ProcessMemory&) = delete;

        bool attach_external(const std::wstring& process_name = L"RobloxPlayerBeta.exe");
        bool attach_self(const std::wstring& module_name = L"RobloxPlayerBeta.exe");
        void detach();

        bool attached() const { return process_ != nullptr; }
        bool alive() const;
        std::uintptr_t base() const { return base_; }
        std::size_t module_size() const { return module_size_; }
        std::uint32_t pid() const { return pid_; }
        const std::string& version() const { return version_; }

        bool read_raw(std::uintptr_t address, void* out, std::size_t size) const;

        template <typename T>
        bool read(std::uintptr_t address, T& value) const
        {
            value = T{};
            return read_raw(address, &value, sizeof(T));
        }

        template <typename T>
        T read(std::uintptr_t address) const
        {
            T value{};
            read(address, value);
            return value;
        }

        bool readable(std::uintptr_t address, std::size_t size) const;
        std::string read_string(std::uintptr_t address, std::size_t max_length = 256) const;
        std::string read_instance_class(std::uintptr_t instance) const;
        std::string read_instance_name(std::uintptr_t instance) const;

        std::vector<std::uintptr_t> find_qwords(
            std::uint64_t value, bool private_writable_only = true, std::size_t max_hits = 64) const;

    private:
        HANDLE process_ = nullptr;
        bool owns_ = false;
        std::uintptr_t base_ = 0;
        std::size_t module_size_ = 0;
        std::uint32_t pid_ = 0;
        std::string version_;
    };
}
