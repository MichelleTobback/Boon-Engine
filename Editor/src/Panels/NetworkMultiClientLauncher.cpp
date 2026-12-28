#include "Panels/NetworkMultiClientLauncher.h"

#ifdef _WIN32
#include <windows.h>
#include <map>
#include <chrono>
#include <thread>

namespace
{
    struct KeyLess
    {
        bool operator()(const std::wstring& a, const std::wstring& b) const
        {
            return _wcsicmp(a.c_str(), b.c_str()) < 0;
        }
    };
    using Environment = std::map<std::wstring, std::wstring, KeyLess>;

    Environment InheritedEnvironment()
    {
        Environment env;
        auto* block = GetEnvironmentStringsW();
        if (!block) return env;
        for (auto* p = block; *p; p += wcslen(p) + 1)
        {
            const std::wstring line(p);
            const auto eq = line.find(L'=', 1);
            if (eq != std::wstring::npos) env[line.substr(0, eq)] = line.substr(eq + 1);
        }
        FreeEnvironmentStringsW(block);
        return env;
    }

    BOOL CALLBACK CloseWindowForPid(HWND window, LPARAM pid)
    {
        DWORD owner{};
        GetWindowThreadProcessId(window, &owner);
        if (owner == DWORD(pid)) PostMessageW(window, WM_CLOSE, 0, 0);
        return TRUE;
    }
}
#endif

namespace BoonEditor
{
    std::filesystem::path NetworkMultiClientLauncher::RuntimeExecutable()
    {
#ifdef _WIN32
        wchar_t buffer[32768]{};
        const auto count = GetModuleFileNameW(nullptr, buffer, DWORD(std::size(buffer)));
        if (count && count < std::size(buffer))
        {
            auto directory = std::filesystem::path(buffer).parent_path();
            if (std::filesystem::exists(directory / "Runtime.exe")) return directory / "Runtime.exe";
            return directory.parent_path() / "Runtime" / "Runtime.exe";
        }
#endif
        return {};
    }

    bool NetworkMultiClientLauncher::Launch(const NetworkLaunchOptions& options, std::string* error)
    {
        if (error) error->clear();
        auto fail = [&](const std::string& reason)
        {
            if (error) *error = reason;
            Stop();
            return false;
        };
#ifdef _WIN32
        if (IsRunning()) return false;
        const auto exe = options.runtimeFile.empty() ? RuntimeExecutable() : options.runtimeFile;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(exe, ec)) return fail("Build Runtime before launching a session.");
        if (!std::filesystem::is_regular_file(options.projectFile, ec)) return fail("Save the project before launching.");
        if (!options.port || options.port > 65535 || options.clients < 2 || options.clients > 4)
            return fail("Select a valid port and two to four clients.");
        std::filesystem::create_directories(options.statsDirectory, ec);
        if (ec) return fail("Cannot create the session diagnostics directory.");
        auto env = InheritedEnvironment();
        env[L"BOON_NET_PORT"] = std::to_wstring(options.port);
        env[L"BOON_NET_CLIENTS"] = std::to_wstring(options.clients);
        env[L"BOON_NET_RTT_MS"] = std::to_wstring(options.rttMs);
        env[L"BOON_NET_JITTER_MS"] = std::to_wstring(options.jitterMs);
        env[L"BOON_NET_LOSS_PERCENT"] = std::to_wstring(options.lossPercent);
        for (unsigned i = 0; i <= options.clients; ++i)
        {
            const std::wstring role = i ? L"client" : L"server";
            const auto stats = options.statsDirectory / (role + std::to_wstring(i) + L".txt");
            env[L"BOON_NET_ROLE"] = role;
            env[L"BOON_NET_STATS_PATH"] = stats.wstring();
            std::wstring block;
            for (const auto& [key, value] : env)
            {
                block += key + L"=" + value;
                block.push_back(0);
            }
            block.push_back(0);
            std::wstring cmd = L"\"" + exe.wstring() + L"\" \"" + options.projectFile.wstring() + L"\"";
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW, block.data(), exe.parent_path().c_str(), &si, &pi))
                return fail("Runtime launch failed with Windows error " + std::to_string(GetLastError()));
            CloseHandle(pi.hThread);
            m_processes.push_back({pi.hProcess, pi.dwProcessId});
            if (!i) std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
        return true;
#else
        return fail("Local multi-client launch requires Windows.");
#endif
    }

    bool NetworkMultiClientLauncher::AllAlive() const
    {
#ifdef _WIN32
        for (const auto& process : m_processes)
            if (WaitForSingleObject(process.handle, 0) != WAIT_TIMEOUT) return false;
#endif
        return IsRunning();
    }

    void NetworkMultiClientLauncher::Stop()
    {
#ifdef _WIN32
        for (const auto& process : m_processes)
            if (WaitForSingleObject(process.handle, 0) == WAIT_TIMEOUT)
                EnumWindows(CloseWindowForPid, process.pid);
        const auto until = GetTickCount64() + 2000;
        for (const auto& process : m_processes)
        {
            const auto now = GetTickCount64();
            if (WaitForSingleObject(process.handle, until > now ? DWORD(until - now) : 0) == WAIT_TIMEOUT)
            {
                TerminateProcess(process.handle, 1);
                WaitForSingleObject(process.handle, 500);
            }
            CloseHandle(process.handle);
        }
#endif
        m_processes.clear();
    }
}
