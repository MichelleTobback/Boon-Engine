#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace BoonEditor
{
    struct NetworkLaunchOptions
    {
        std::filesystem::path projectFile;
        std::filesystem::path runtimeFile; // default to Runtime beside the editor build
        unsigned port = 27020;
        unsigned clients = 2;
        unsigned rttMs = 0;
        unsigned jitterMs = 0;
        unsigned lossPercent = 0;
        std::filesystem::path statsDirectory;
    };

    // Owns the editor-launched server and local runtime client processes.
    class NetworkMultiClientLauncher final
    {
    public:
        NetworkMultiClientLauncher() = default;
        NetworkMultiClientLauncher(const NetworkMultiClientLauncher&) = delete;
        NetworkMultiClientLauncher& operator=(const NetworkMultiClientLauncher&) = delete;
        ~NetworkMultiClientLauncher() { Stop(); }
        bool Launch(const NetworkLaunchOptions& options, std::string* error = nullptr);
        void Stop();
        bool IsRunning() const noexcept { return !m_processes.empty(); }
        std::size_t ProcessCount() const noexcept { return m_processes.size(); }
        bool AllAlive() const;
        static std::filesystem::path RuntimeExecutable();

    private:
        struct Process { void* handle{}; unsigned long pid{}; };
        std::vector<Process> m_processes;
    };
}
