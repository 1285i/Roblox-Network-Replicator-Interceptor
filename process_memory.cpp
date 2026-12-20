#include "process_memory.hpp"

#include <TlHelp32.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "net_offsets.hpp"

namespace net
{
    namespace
    {
        bool plausible(std::uintptr_t address)
        {
            return address >= 0x10000 && address <= 0x7FFFFFFFFFFF && address != 0xCCCCCCCCCCCCCCCC;
        }

        DWORD find_process(const wchar_t* name)
        {
            const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snapshot == INVALID_HANDLE_VALUE)
            {
                return 0;
            }

            PROCESSENTRY32W entry{};
            entry.dwSize = sizeof(entry);

            DWORD result = 0;

            for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry))
            {
                if (lstrcmpiW(entry.szExeFile, name) == 0)
                {
                    result = entry.th32ProcessID;
                    break;
                }
            }

            CloseHandle(snapshot);
            return result;
        }

        bool find_module(const DWORD process_id, const wchar_t* name, std::uintptr_t& base, std::size_t& size,
            std::wstring& path)
        {
            const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, process_id);
            if (snapshot == INVALID_HANDLE_VALUE)
            {
                return false;
            }

            MODULEENTRY32W entry{};
            entry.dwSize = sizeof(entry);

            bool found = false;

            for (BOOL ok = Module32FirstW(snapshot, &entry); ok; ok = Module32NextW(snapshot, &entry))
            {
                if (lstrcmpiW(entry.szModule, name) != 0)
                {
                    continue;
                }

                base = reinterpret_cast<std::uintptr_t>(entry.modBaseAddr);
                size = entry.modBaseSize;
                path = entry.szExePath;
                found = true;
                break;
            }

            CloseHandle(snapshot);
            return found;
        }

        std::string file_version(const std::wstring& path)
        {
            DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
            if (size == 0)
            {
                return {};
            }

            std::vector<unsigned char> data(size);
            if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
            {
                return {};
            }

            void* translation = nullptr;
            UINT length = 0;

            if (VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", &translation, &length) &&
                translation != nullptr && length >= 4)
            {
                const auto* pair = static_cast<const unsigned short*>(translation);

                wchar_t key[64] = {};
                swprintf_s(key, L"\\StringFileInfo\\%04X%04X\\FileVersion", pair[0], pair[1]);

                wchar_t* text = nullptr;
                if (VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&text), &length) && text != nullptr)
                {
                    char narrow[64] = {};
                    const int written = WideCharToMultiByte(CP_UTF8, 0, text, -1, narrow, sizeof(narrow), nullptr, nullptr);

                    if (written > 1)
                    {
                        std::string version = narrow;

                        for (char& character : version)
                        {
                            if (character == ',' || character == ' ')
                            {
                                character = '.';
                            }
                        }

                        while (version.find("..") != std::string::npos)
                        {
                            version.replace(version.find(".."), 2, ".");
                        }

                        return version;
                    }
                }
            }

            VS_FIXEDFILEINFO* info = nullptr;

            if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) || info == nullptr)
            {
                return {};
            }

            char text[64] = {};
            std::snprintf(text, sizeof(text), "%u.%u.%u.%u",
                static_cast<unsigned>(HIWORD(info->dwFileVersionMS)),
                static_cast<unsigned>(LOWORD(info->dwFileVersionMS)),
                static_cast<unsigned>(HIWORD(info->dwFileVersionLS)),
                static_cast<unsigned>(LOWORD(info->dwFileVersionLS)));

            return text;
        }

        std::size_t image_size(const std::uintptr_t base)
        {
            if (!plausible(base))
            {
                return 0;
            }

            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0)
            {
                return 0;
            }

            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + static_cast<std::uintptr_t>(dos->e_lfanew));
            if (nt->Signature != IMAGE_NT_SIGNATURE)
            {
                return 0;
            }

            return nt->OptionalHeader.SizeOfImage;
        }

        bool page_readable(const DWORD protect)
        {
            const DWORD value = protect & 0xFF;

            return value == PAGE_READONLY || value == PAGE_READWRITE || value == PAGE_WRITECOPY ||
                value == PAGE_EXECUTE_READ || value == PAGE_EXECUTE_READWRITE || value == PAGE_EXECUTE_WRITECOPY;
        }

        bool page_writable(const DWORD protect)
        {
            const DWORD value = protect & 0xFF;

            return value == PAGE_READWRITE || value == PAGE_WRITECOPY || value == PAGE_EXECUTE_READWRITE ||
                value == PAGE_EXECUTE_WRITECOPY;
        }
    }

    ProcessMemory::~ProcessMemory()
    {
        detach();
    }

    bool ProcessMemory::attach_external(const std::wstring& process_name)
    {
        detach();

        const DWORD id = find_process(process_name.c_str());
        if (id == 0)
        {
            return false;
        }

        std::uintptr_t module_base = 0;
        std::size_t module_bytes = 0;
        std::wstring path;

        if (!find_module(id, process_name.c_str(), module_base, module_bytes, path) || module_base == 0)
        {
            return false;
        }

        const HANDLE handle = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | SYNCHRONIZE, FALSE, id);
        if (handle == nullptr)
        {
            return false;
        }

        process_ = handle;
        owns_ = true;
        base_ = module_base;
        module_size_ = module_bytes;
        pid_ = id;
        version_ = file_version(path);
        return true;
    }

    bool ProcessMemory::attach_self(const std::wstring& module_name)
    {
        detach();

        const HMODULE module = GetModuleHandleW(module_name.c_str());
        if (module == nullptr)
        {
            return false;
        }

        wchar_t path[MAX_PATH] = {};
        if (GetModuleFileNameW(module, path, MAX_PATH) == 0)
        {
            return false;
        }

        base_ = reinterpret_cast<std::uintptr_t>(module);
        module_size_ = image_size(base_);
        pid_ = GetCurrentProcessId();
        version_ = file_version(path);
        process_ = GetCurrentProcess();
        owns_ = false;
        return true;
    }

    void ProcessMemory::detach()
    {
        if (owns_ && process_ != nullptr)
        {
            CloseHandle(process_);
        }

        process_ = nullptr;
        owns_ = false;
        base_ = 0;
        module_size_ = 0;
        pid_ = 0;
        version_.clear();
    }

    bool ProcessMemory::alive() const
    {
        if (process_ == nullptr)
        {
            return false;
        }

        if (!owns_)
        {
            return true;
        }

        return WaitForSingleObject(process_, 0) == WAIT_TIMEOUT;
    }

    bool ProcessMemory::read_raw(const std::uintptr_t address, void* out, const std::size_t size) const
    {
        if (process_ == nullptr || out == nullptr || size == 0 || !plausible(address))
        {
            return false;
        }

        SIZE_T read_count = 0;
        if (!ReadProcessMemory(process_, reinterpret_cast<LPCVOID>(address), out, size, &read_count))
        {
            return false;
        }

        return read_count == size;
    }

    bool ProcessMemory::readable(const std::uintptr_t address, const std::size_t size) const
    {
        if (process_ == nullptr || size == 0 || !plausible(address))
        {
            return false;
        }

        if (address > (std::numeric_limits<std::uintptr_t>::max)() - size)
        {
            return false;
        }

        MEMORY_BASIC_INFORMATION info{};
        if (VirtualQueryEx(process_, reinterpret_cast<LPCVOID>(address), &info, sizeof(info)) == 0)
        {
            return false;
        }

        if (info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0 || !page_readable(info.Protect))
        {
            return false;
        }

        const auto region_begin = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        const auto region_end = region_begin + info.RegionSize;

        return address >= region_begin && address + size <= region_end;
    }

    std::string ProcessMemory::read_string(const std::uintptr_t address, const std::size_t max_length) const
    {
        if (!plausible(address))
        {
            return {};
        }

        const std::uint64_t length = read<std::uint64_t>(address + offsets::string_length);
        if (length == 0 || length > max_length)
        {
            return {};
        }

        const std::uint64_t capacity = read<std::uint64_t>(address + offsets::string_capacity);

        if (capacity < offsets::string_small_capacity && length >= offsets::string_small_capacity)
        {
            return {};
        }

        const std::uintptr_t text = capacity >= offsets::string_small_capacity
            ? static_cast<std::uintptr_t>(read<std::uint64_t>(address))
            : address;

        if (!plausible(text))
        {
            return {};
        }

        std::string result(static_cast<std::size_t>(length), '\0');
        if (!read_raw(text, result.data(), result.size()))
        {
            return {};
        }

        while (!result.empty() && result.back() == '\0')
        {
            result.pop_back();
        }

        return result;
    }

    std::string ProcessMemory::read_instance_class(const std::uintptr_t instance) const
    {
        if (instance == 0)
        {
            return {};
        }

        const std::uintptr_t descriptor = read<std::uint64_t>(instance + offsets::instance_class_descriptor);
        if (descriptor == 0)
        {
            return {};
        }

        const std::uintptr_t class_string = read<std::uint64_t>(descriptor + offsets::instance_class_name);
        if (class_string == 0)
        {
            return {};
        }

        return read_string(class_string);
    }

    std::string ProcessMemory::read_instance_name(const std::uintptr_t instance) const
    {
        if (instance == 0)
        {
            return {};
        }

        const std::uintptr_t container = read<std::uint64_t>(instance + offsets::instance_name);
        if (container == 0)
        {
            return {};
        }

        return read_string(container);
    }

    std::vector<std::uintptr_t> ProcessMemory::find_qwords(
        const std::uint64_t value, const bool private_writable_only, const std::size_t max_hits) const
    {
        std::vector<std::uintptr_t> hits;

        if (process_ == nullptr || max_hits == 0)
        {
            return hits;
        }

        constexpr std::size_t chunk_size = 1 << 20;
        std::vector<unsigned char> buffer(chunk_size);

        std::uintptr_t cursor = 0x10000;
        constexpr std::uintptr_t max_address = 0x7FFFFFFEFFFF;

        while (cursor < max_address && hits.size() < max_hits)
        {
            MEMORY_BASIC_INFORMATION info{};
            if (VirtualQueryEx(process_, reinterpret_cast<LPCVOID>(cursor), &info, sizeof(info)) == 0)
            {
                break;
            }

            const auto region_begin = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
            const auto region_end = region_begin + info.RegionSize;

            if (region_end <= cursor)
            {
                break;
            }

            if (info.State == MEM_COMMIT && (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0)
            {
                const bool allowed = page_readable(info.Protect) &&
                    (!private_writable_only || (info.Type == MEM_PRIVATE && page_writable(info.Protect)));

                if (allowed)
                {
                    for (std::uintptr_t chunk = region_begin; chunk < region_end && hits.size() < max_hits; chunk += chunk_size)
                    {
                        const std::size_t size = static_cast<std::size_t>(
                            (std::min<std::uintptr_t>)(chunk_size, region_end - chunk));

                        SIZE_T read_count = 0;
                        if (!ReadProcessMemory(process_, reinterpret_cast<LPCVOID>(chunk), buffer.data(), size, &read_count) ||
                            read_count < sizeof(std::uint64_t))
                        {
                            continue;
                        }

                        const std::size_t count = static_cast<std::size_t>(read_count) / sizeof(std::uint64_t);
                        for (std::size_t index = 0; index < count; ++index)
                        {
                            std::uint64_t current = 0;
                            std::memcpy(&current, buffer.data() + index * sizeof(std::uint64_t), sizeof(current));

                            if (current == value)
                            {
                                hits.push_back(chunk + index * sizeof(std::uint64_t));
                                if (hits.size() >= max_hits)
                                {
                                    break;
                                }
                            }
                        }
                    }
                }
            }

            cursor = region_end;
        }

        return hits;
    }
}
