#include "Core/EditorState.h"
#include "Project/ProjectLoader.h"
#include <Core/Application.h>

#include <iostream>
#include <algorithm>
#include <cctype>
#include <Assets/Importer/AssetImporterRegistry.h>
#include <Assets/Importer/ShaderImporter.h>
#include <Assets/Importer/MeshImporter.h>
#include <Assets/Importer/AnimationControllerImporter.h>
#include <Assets/Importer/MaterialImporter.h>
#include <Assets/Importer/TextureImporter.h>
#include <Assets/Importer/AudioImporter.h>
#include <Assets/Importer/PrefabImporter.h>

using namespace BoonEditor;

Boon::ProjectConfig CreateDefaultEditorConfig()
{
    Boon::ProjectConfig config{};
    Boon::ProjectLoader::ApplyDefaults(config);

    config.Name = "Boon Editor";
    config.Runtime.GameModule = "Editor";
    config.Runtime.EnabledModules.clear();

    config.Runtime.ProjectRoot = std::filesystem::current_path();
    config.Runtime.AssetsRoot = config.Runtime.ProjectRoot / "Assets";
    config.Runtime.SavedRoot = config.Runtime.ProjectRoot / "Saved";

    config.Runtime.Window.Title = "Boon Editor";

    return config;
}

Boon::ProjectConfig ProjectConfigFromArgs(int argc, char** argv)
{
    if (argc <= 1)
        return CreateDefaultEditorConfig();

    const std::filesystem::path path = argv[1];

    auto result = Boon::ProjectLoader::LoadFromFile(path);

    if (!result.Succeeded())
    {
        std::cerr << "Failed to load project: " << path.string() << "\n";

        return CreateDefaultEditorConfig();
    }

    return result.Value;
}

int Run(int argc, char** argv)
{
    if (argc == 3 && std::string_view(argv[2]) == "--import-3d")
    {
        auto project = Boon::ProjectLoader::LoadFromFile(std::filesystem::absolute(argv[1]));
        if (!project.Succeeded()) return 2;
        const auto& config = project.Value.Runtime;
        const auto output = config.ProjectRoot / "generated/Assets";
        for (const auto& source : { config.EngineContentRoot, config.AssetsRoot })
        {
            const auto root = output / (source == config.AssetsRoot ? "Game" : "Engine");
            Boon::AssetLibrary assets(root);
            assets.LoadManifest(root / "AssetManifest.json");
            Boon::AssetImporterRegistry importer;
            importer.AddAssetRoot(source, root);
            importer.BindToAssetLibrary(assets);
            importer.RegisterImporter<Boon::ShaderImporter>();
            importer.RegisterImporter<Boon::MeshImporter>();
            importer.RegisterImporter<Boon::AnimationControllerImporter>();
            importer.RegisterImporter<Boon::Texture2DImporter>();
            importer.RegisterImporter<Boon::MaterialImporter>();
            importer.RegisterImporter<Boon::AudioImporter>();
            importer.RegisterImporter<Boon::PrefabImporter>();
            for (const auto& file : std::filesystem::recursive_directory_iterator(source))
            {
                if (!file.is_regular_file()) continue;
                const auto& path = file.path();
                auto ext = path.extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(),
                    [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                // Individual GLSL stage sources are not complete BSL programs.
                if (ext != ".bsl" && ext != ".bmat" && ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".hdr" &&
                    ext != ".obj" && ext != ".fbx" && ext != ".gltf" && ext != ".glb" && ext != ".banim" && ext != ".wav" && ext != ".prefab") continue;
                if (!importer.Import(path).IsValid())
                {
                    std::cerr << "Import failed for " << path << std::endl;
                    return 3;
                }
            }
        }
        return 0;
    }
    Boon::ProjectConfig config = ProjectConfigFromArgs(argc, argv);
    config.Runtime.Window.bBorderless = true;

    Boon::Application app{ config.Runtime };
    app.Run(std::make_shared<BoonEditor::EditorState>(config));
    return 0;
}

#if defined(BOON_EDITOR_NO_CONSOLE) && defined(_WIN32)

#include <windows.h>

#include <DbgHelp.h>
#include <filesystem>
#include <fstream>

#pragma comment(lib, "Dbghelp.lib")

static LONG WINAPI BoonUnhandledExceptionHandler(EXCEPTION_POINTERS* exceptionInfo)
{
    std::filesystem::create_directories("Saved/Crashes");

    const auto dumpPath = std::filesystem::path("Saved/Crashes/BoonCrash.dmp");
    const auto logPath = std::filesystem::path("Saved/Crashes/BoonCrash.txt");

    {
        std::ofstream log(logPath, std::ios::out | std::ios::trunc);
        log << "Boon crashed\n";
        log << "Exception code: 0x"
            << std::hex
            << exceptionInfo->ExceptionRecord->ExceptionCode
            << "\n";
        log << "Exception address: "
            << exceptionInfo->ExceptionRecord->ExceptionAddress
            << "\n";
    }

    HANDLE file = CreateFileW(
        dumpPath.wstring().c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (file != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION dumpInfo{};
        dumpInfo.ThreadId = GetCurrentThreadId();
        dumpInfo.ExceptionPointers = exceptionInfo;
        dumpInfo.ClientPointers = FALSE;

        MiniDumpWriteDump(
            GetCurrentProcess(),
            GetCurrentProcessId(),
            file,
            MiniDumpWithDataSegs,
            &dumpInfo,
            nullptr,
            nullptr);

        CloseHandle(file);
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    SetUnhandledExceptionFilter(BoonUnhandledExceptionHandler);
    return Run(__argc, __argv);
}

#else

int main(int argc, char** argv)
{
    return Run(argc, argv);
}

#endif
