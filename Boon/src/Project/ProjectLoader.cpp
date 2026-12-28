#include "Project/ProjectLoader.h"
#include "Core/FileSystem.h"
#include "BoonDebug/Logger.h"

#include <cstdlib>
#include <stdexcept>

#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace Boon
{
    static std::filesystem::path s_exepath{};

    void from_json(const json& j, ENetDriverMode& mode)
    {
        const std::string value = j.get<std::string>();

        if (value == "Standalone")
            mode = ENetDriverMode::Standalone;
        else if (value == "Client")
            mode = ENetDriverMode::Client;
        else if (value == "ListenServer")
            mode = ENetDriverMode::ListenServer;
        else if (value == "DedicatedServer")
            mode = ENetDriverMode::DedicatedServer;
        else
            throw std::runtime_error("Invalid DriverMode: " + value);
    }

    void to_json(json& j, const ENetDriverMode& mode)
    {
        switch (mode)
        {
        case ENetDriverMode::Standalone:      j = "Standalone"; break;
        case ENetDriverMode::Client:          j = "Client"; break;
        case ENetDriverMode::ListenServer:    j = "ListenServer"; break;
        case ENetDriverMode::DedicatedServer: j = "DedicatedServer"; break;
        default:                              j = "Standalone"; break;
        }
    }

    void from_json(const json& j, RuntimeConfig::WindowSettings& w)
    {
        if (j.contains("Title"))        j.at("Title").get_to(w.Title);
        if (j.contains("Width"))        j.at("Width").get_to(w.Width);
        if (j.contains("Height"))       j.at("Height").get_to(w.Height);
        if (j.contains("bFullscreen"))  j.at("bFullscreen").get_to(w.bFullscreen);
        if (j.contains("bResizable"))   j.at("bResizable").get_to(w.bResizable);
        if (j.contains("bBorderless"))  j.at("bBorderless").get_to(w.bBorderless);
    }

    void to_json(json& j, const RuntimeConfig::WindowSettings& w)
    {
        j = json{
            { "Title",        w.Title },
            { "Width",        w.Width },
            { "Height",       w.Height },
            { "bFullscreen",  w.bFullscreen },
            { "bResizable",   w.bResizable },
            { "bBorderless",  w.bBorderless }
        };
    }

    void from_json(const json& j, RuntimeConfig::RenderSettings& r)
    {
        if (j.contains("bVSync"))   j.at("bVSync").get_to(r.bVSync);
        if (j.contains("Renderer")) j.at("Renderer").get_to(r.Renderer);
    }

    void to_json(json& j, const RuntimeConfig::RenderSettings& r)
    {
        j = json{
            { "bVSync",   r.bVSync },
            { "Renderer", r.Renderer }
        };
    }

    void from_json(const json& j, NetworkSettings& n)
    {
        if (j.contains("DriverMode")) j.at("DriverMode").get_to(n.NetMode);
        if (j.contains("SnapshotRateHz")) j.at("SnapshotRateHz").get_to(n.SnapshotRateHz);
    }

    void to_json(json& j, const NetworkSettings& n)
    {
        j = json{
            { "DriverMode", n.NetMode }
        };
        if (n.SnapshotRateHz) j["SnapshotRateHz"] = n.SnapshotRateHz;
    }

    void from_json(const json& j, RuntimeConfig& r)
    {
        if (j.contains("AssetsRoot")) j.at("AssetsRoot").get_to(r.AssetsRoot);

        if (j.contains("StartupScene")) j.at("StartupScene").get_to(r.StartupScene);
        if (j.contains("GameModule"))   j.at("GameModule").get_to(r.GameModule);

        if (j.contains("EnabledModules"))
            j.at("EnabledModules").get_to(r.EnabledModules);

        if (j.contains("Window"))
            j.at("Window").get_to(r.Window);

        if (j.contains("Render"))
            j.at("Render").get_to(r.Render);

        if (j.contains("Network"))
            j.at("Network").get_to(r.Network);
    }

    void to_json(json& j, const RuntimeConfig& r)
    {
        j = json{
            { "AssetsRoot",     r.AssetsRoot.string() },
            { "StartupScene",   r.StartupScene },
            { "GameModule",     r.GameModule },
            { "EnabledModules", r.EnabledModules },
            { "Window",         r.Window },
            { "Render",         r.Render },
            { "Network",        r.Network }
        };
    }

    void from_json(const json&, ProjectConfig::EditorConfig&)
    {
    }

    void to_json(json&, const ProjectConfig::EditorConfig&)
    {
    }

    void from_json(const json& j, ProjectConfig& p)
    {
        if (j.contains("Name"))    j.at("Name").get_to(p.Name);
        if (j.contains("Version")) j.at("Version").get_to(p.Version);

        if (j.contains("Runtime"))
            j.at("Runtime").get_to(p.Runtime);

        if (j.contains("Editor"))
            j.at("Editor").get_to(p.Editor);
    }

    void to_json(json& j, const ProjectConfig& p)
    {
        j = json{
            { "Name",    p.Name },
            { "Version", p.Version },
            { "Runtime", p.Runtime },
            { "Editor",  p.Editor }
        };
    }

    static std::filesystem::path GetEnvPath(const char* name)
    {
        const char* value = std::getenv(name);
        if (!value || !*value)
            return {};

        return FileSystem::Normalize(std::filesystem::path(value));
    }

    static std::filesystem::path ResolveSdkRoot()
    {
        if (auto sdk = GetEnvPath("BOON_SDK_ROOT"); !sdk.empty())
            return sdk;

        if (auto engine = GetEnvPath("BOON_ENGINE_ROOT"); !engine.empty())
            return engine;

        return {};
    }

    static std::filesystem::path ResolveInstallRoot()
    {
        if (auto install = GetEnvPath("BOON_INSTALL_ROOT"); !install.empty())
            return install;

        if (auto engine = GetEnvPath("BOON_ENGINE_ROOT"); !engine.empty())
            return engine;

        return {};
    }

    static std::filesystem::path ResolveEditorResourcesRoot()
    {
        const std::filesystem::path exeDir =
            FileSystem::ParentPath(FileSystem::ExecutablePath());

        const std::filesystem::path installedEditorAssets =
            FileSystem::Normalize(exeDir / "Assets");

        if (FileSystem::Exists(installedEditorAssets))
            return installedEditorAssets;

        const std::filesystem::path installRoot = ResolveInstallRoot();

        if (!installRoot.empty())
        {
            const std::filesystem::path installEditorAssets =
                FileSystem::Normalize(installRoot / "Editor" / "Assets");

            if (FileSystem::Exists(installEditorAssets))
                return installEditorAssets;
        }

        const std::filesystem::path sourceEditorAssets =
            FileSystem::Normalize(exeDir / ".." / ".." / ".." / "Editor" / "Assets");

        if (FileSystem::Exists(sourceEditorAssets))
            return sourceEditorAssets;

        return installedEditorAssets;
    }

    static std::filesystem::path ResolveEngineContentRoot()
    {
        const std::filesystem::path sdkRoot = ResolveSdkRoot();

        if (!sdkRoot.empty())
            return FileSystem::Normalize(sdkRoot / "Boon" / "Assets");

        const std::filesystem::path exeDir =
            FileSystem::ParentPath(FileSystem::ExecutablePath());

        return FileSystem::Normalize(exeDir / ".." / ".." / ".." / "Boon" / "Assets");
    }

    TResult<ProjectConfig> ProjectLoader::LoadFromFile(const std::filesystem::path& projectFilePath)
    {
        TResult<ProjectConfig> result{};

        std::filesystem::path p = FileSystem::Normalize(projectFilePath);

        static bool sIsInitialized = false;
        if (!sIsInitialized)
        {
            s_exepath = FileSystem::ParentPath(FileSystem::ExecutablePath());

            if (!s_exepath.empty())
                std::filesystem::current_path(s_exepath);

            sIsInitialized = true;
        }

        if (p.empty())
        {
            ProjectLoadError err;
            err.Code = EProjectLoadErrorCode::InvalidConfig;
            err.Message = "Project file path is empty.";

            result.Error = err;

            BOON_LOG_ERROR("{}", err.Message);
            return result;
        }

        if (!FileSystem::Exists(p))
        {
            ProjectLoadError err;
            err.Code = EProjectLoadErrorCode::FileNotFound;
            err.Message = "Project file does not exist: " + p.string();

            result.Error = err;

            BOON_LOG_ERROR("{}", err.Message);
            return result;
        }

        const std::string fileText = FileSystem::ReadText(p);

        if (fileText.empty())
        {
            ProjectLoadError err;
            err.Code = EProjectLoadErrorCode::FileReadFailed;
            err.Message = "Failed to read project file: " + p.string();

            result.Error = err;

            BOON_LOG_ERROR("{}", err.Message);
            return result;
        }

        ProjectConfig config{};
        ApplyDefaults(config);

        std::string parseError;
        if (!DeserializeProjectConfig(fileText, config, parseError))
        {
            ProjectLoadError err;
            err.Code = EProjectLoadErrorCode::ParseFailed;
            err.Message = "Failed to parse project file '" + p.string() + "': " + parseError;

            result.Error = err;

            BOON_LOG_ERROR("{}", err.Message);
            return result;
        }

        ApplyDefaults(config);
        ResolvePaths(config, p);

        ProjectLoadError validationError{};
        if (!Validate(config, validationError))
        {
            result.Error = validationError;

            BOON_LOG_ERROR("{}", validationError.Message);
            return result;
        }

        result.Value = std::move(config);

        const std::filesystem::path absoluteProjectRoot =
            FileSystem::Absolute(FileSystem::ParentPath(p));

        if (!absoluteProjectRoot.empty())
            std::filesystem::current_path(absoluteProjectRoot);

        return result;
    }

    std::filesystem::path GetBinRelativeToExe()
    {
        const std::filesystem::path exe = FileSystem::ExecutablePath();

        const std::filesystem::path configDir =
            FileSystem::ParentPath(FileSystem::ParentPath(exe));

        const std::filesystem::path binDir =
            FileSystem::ParentPath(configDir);

        return binDir.filename() / configDir.filename();
    }

    void ProjectLoader::ApplyDefaults(ProjectConfig& config)
    {
        if (config.Name.empty())
            config.Name = "Boon Project";

        if (config.Version == 0)
            config.Version = 1;

        if (config.Runtime.StartupScene.empty())
            config.Runtime.StartupScene = "Scenes/Main.scene";

        if (config.Runtime.AssetsRoot.empty())
            config.Runtime.AssetsRoot = "Assets";

        if (config.Runtime.IntermediateRoot.empty())
            config.Runtime.IntermediateRoot = GetBinRelativeToExe();

        if (config.Runtime.SavedRoot.empty())
            config.Runtime.SavedRoot = "Saved";

        if (config.Runtime.Window.Title.empty())
            config.Runtime.Window.Title = config.Name;

        const std::filesystem::path sdkRoot = ResolveSdkRoot();

        if (!sdkRoot.empty())
            config.Runtime.EngineRoot = FileSystem::Normalize(sdkRoot / "Boon");
        else
            config.Runtime.EngineRoot = FileSystem::Normalize(s_exepath / ".." / ".." / ".." / "Boon");

        config.Runtime.EngineContentRoot = ResolveEngineContentRoot();
        config.Editor.EditorResourcesRoot = ResolveEditorResourcesRoot();
    }

    bool ProjectLoader::SaveToFile(const std::filesystem::path& location, const ProjectConfig& projectConfig)
    {
        if (location.empty())
            return false;

        const std::filesystem::path filePath =
            FileSystem::Normalize(location / (projectConfig.Name + ".bproj"));

        try
        {
            const json j = projectConfig;
            const std::string text = j.dump(4);

            if (!FileSystem::WriteText(filePath, text))
            {
                BOON_LOG_ERROR("Failed to save project file: {}", filePath.string());
                return false;
            }

            BOON_LOG("Project .bproj file saved at: {}", filePath.string());
            return true;
        }
        catch (const std::exception&)
        {
            BOON_LOG_ERROR("Failed to save project file: {}", filePath.string());
            return false;
        }
    }

    void ProjectLoader::ResolvePaths(ProjectConfig& config, const std::filesystem::path& projectFilePath)
    {
        const std::filesystem::path projectRoot =
            FileSystem::Normalize(FileSystem::ParentPath(projectFilePath));

        config.Runtime.ProjectRoot = projectRoot;

        auto ResolveRelativeToProject = [&projectRoot](std::filesystem::path& path)
            {
                if (path.empty())
                    return;

                if (path.is_relative())
                    path = projectRoot / path;

                path = FileSystem::Normalize(path);
            };

        ResolveRelativeToProject(config.Runtime.AssetsRoot);
        ResolveRelativeToProject(config.Runtime.SavedRoot);
    }

    bool ProjectLoader::Validate(const ProjectConfig& config, ProjectLoadError& outError)
    {
        if (config.Version == 0)
        {
            outError.Code = EProjectLoadErrorCode::UnsupportedVersion;
            outError.Message = "Project version 0 is invalid.";
            return false;
        }

        if (config.Version > 1)
        {
            outError.Code = EProjectLoadErrorCode::UnsupportedVersion;
            outError.Message = "Unsupported project version: " + std::to_string(config.Version);
            return false;
        }

        if (config.Name.empty())
        {
            outError.Code = EProjectLoadErrorCode::InvalidConfig;
            outError.Message = "Project name must not be empty.";
            return false;
        }

        if (config.Runtime.Window.Width == 0 || config.Runtime.Window.Height == 0)
        {
            outError.Code = EProjectLoadErrorCode::InvalidConfig;
            outError.Message = "Window width and height must be greater than zero.";
            return false;
        }

        if (config.Runtime.GameModule.empty())
        {
            outError.Code = EProjectLoadErrorCode::InvalidConfig;
            outError.Message = "Runtime.GameModule must not be empty.";
            return false;
        }

        if (config.Runtime.StartupScene.empty())
        {
            outError.Code = EProjectLoadErrorCode::InvalidConfig;
            outError.Message = "Runtime.StartupScene must not be empty.";
            return false;
        }

        return true;
    }

    bool ProjectLoader::ReadTextFile(const std::filesystem::path& path, std::string& outText)
    {
        outText = FileSystem::ReadText(path);
        return !outText.empty();
    }

    bool ProjectLoader::DeserializeProjectConfig(
        const std::string& text,
        ProjectConfig& outConfig,
        std::string& outErrorMessage)
    {
        if (text.empty())
        {
            outErrorMessage = "File is empty.";
            return false;
        }

        try
        {
            const json j = json::parse(text);
            j.get_to(outConfig);
            return true;
        }
        catch (const std::exception& e)
        {
            outErrorMessage = e.what();
            return false;
        }
    }
}