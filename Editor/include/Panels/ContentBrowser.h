#pragma once
#include "Core/BoonEditor.h"
#include "EditorPanel.h"
#include "Assets/AssetDatabase.h"
#include "Assets/AssetDirectoryScanner.h"
#include "Assets/AssetPreview.h"
#include "Assets/AssetReferences.h"

#include <string>
#include <vector>
#include <unordered_map>
#include <filesystem>

namespace BoonEditor
{
    class ContentBrowser : public EditorPanel
    {
    public:
        ContentBrowser(EditorContext* pContext, const std::string& name, AssetContext* pAsset, AssetDirectoryScanner& scanner);

        virtual void Update() override;
        AssetHandle ConsumeAssetRelease();

    protected:
        virtual void OnRenderUI() override;

    private:
        struct FolderNode
        {
            std::string name;          // Folder name only (Textures, Scripts, etc.)
            std::string fullPath;      // Full OS path
            std::string logicalPath;   // Relative path
            std::vector<std::string> assets;          // Only assets from AssetDatabase
            std::unordered_map<std::string, FolderNode*> children;  // Real folders

            FolderNode(
                const std::string& name = "",
                const std::string& full = "",
                const std::string& logical = "")
                : name(name)
                , fullPath(full)
                , logicalPath(logical)
            {
            }
        };

        FolderNode m_RootFolder;
        FolderNode* m_CurrentFolder = nullptr;
        float m_HierarchyWidth = 250.f;

        char m_SearchBuffer[256];

        AssetContext* m_pSelectedAsset;
        AssetHandle m_PressedAsset{0};
        AssetDirectoryScanner& m_Scanner;
        AssetPreview m_Preview;
        AssetReferences m_References;
        enum class Action { None, Inspect, Issues, Rename, Delete };
        Action m_Action = Action::None;
        bool m_RequestAction = false, m_IsFolder = false;
        AssetHandle m_Inspected{0};
        fs::path m_Target;
        char m_NewName[256]{};
        std::string m_Feedback;
        std::vector<std::string> m_UsedBy;
        void Request(Action action, AssetHandle id = UUID::Null, fs::path folder = {});
        void DrawActions();
        void QueueImport(fs::path key, fs::path replacement = {});

        std::filesystem::path m_root{};

        void BuildFolderTree();
        void BuildFoldersFromDisk(const std::string& path, FolderNode* parent);
        void AddAssetToTree(const std::string& path);
        void CollectAssetsRecursive(FolderNode* node, std::vector<std::string>& out);

        void DrawFolderTree(FolderNode* node);
        void DrawContentArea(FolderNode* folder);

        enum class ClipboardMode
        {
            None,
            Copy,
            Cut
        };

        ClipboardMode m_ClipboardMode = ClipboardMode::None;
        bool m_ClipboardIsFolder = false;
        std::string m_ClipboardPath;
    };
}
