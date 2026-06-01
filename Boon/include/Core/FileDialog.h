#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace Boon
{
    class FileDialog
    {
    public:
        using Path = std::filesystem::path;

        struct FileFilter
        {
            std::wstring name;
            std::wstring pattern;
        };

        enum class DialogResult
        {
            Success,
            Cancelled,
            Unsupported,
            Failed
        };

        struct PickedFile
        {
            std::string displayName;
            Path path;
            std::string uri;
        };

        struct Result
        {
            DialogResult status = DialogResult::Cancelled;
            std::vector<PickedFile> files;

            bool Succeeded() const
            {
                return status == DialogResult::Success && !files.empty();
            }

            Path FirstPath() const
            {
                return files.empty() ? Path{} : files.front().path;
            }
        };

        struct Options
        {
            std::wstring title;
            std::wstring acceptLabel;
            Path initialPath;
            std::vector<FileFilter> filters;
            bool allowMultiSelect = false;
        };

        using Callback = std::function<void(const Result&)>;

        static void OpenFileAsync(const Options& options, Callback callback);
        static void OpenFilesAsync(const Options& options, Callback callback);
        static void OpenFolderAsync(const Options& options, Callback callback);

        static Result OpenFileBlocking();
        static Result OpenFileBlocking(const Options& options);

        static Result OpenFilesBlocking();
        static Result OpenFilesBlocking(const Options& options);

        static Result OpenFolderBlocking();
        static Result OpenFolderBlocking(const Options& options);

        static bool IsBlockingSupported();
        static bool IsFolderPickerSupported();
    };
}