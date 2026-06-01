#include "Core/FileDialog.h"

#if defined(_WIN32)

#include <windows.h>
#include <shobjidl.h>

namespace Boon
{
    namespace
    {
        struct ComInitializer
        {
            HRESULT result;

            ComInitializer()
                : result(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))
            {
            }

            ~ComInitializer()
            {
                if (SUCCEEDED(result))
                    CoUninitialize();
            }

            bool Succeeded() const
            {
                return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
            }
        };

        std::string WideToUtf8(const std::wstring& value)
        {
            if (value.empty())
                return {};

            const int size = WideCharToMultiByte(
                CP_UTF8,
                0,
                value.data(),
                static_cast<int>(value.size()),
                nullptr,
                0,
                nullptr,
                nullptr
            );

            std::string result(size, '\0');

            WideCharToMultiByte(
                CP_UTF8,
                0,
                value.data(),
                static_cast<int>(value.size()),
                result.data(),
                size,
                nullptr,
                nullptr
            );

            return result;
        }

        std::vector<COMDLG_FILTERSPEC> BuildFilters(const std::vector<FileDialog::FileFilter>& filters)
        {
            std::vector<COMDLG_FILTERSPEC> specs;
            specs.reserve(filters.size());

            for (const auto& filter : filters)
            {
                specs.push_back(COMDLG_FILTERSPEC{
                    filter.name.c_str(),
                    filter.pattern.c_str()
                    });
            }

            return specs;
        }

        void ApplyOptions(IFileDialog* dialog, const FileDialog::Options& options)
        {
            if (!options.title.empty())
                dialog->SetTitle(options.title.c_str());

            if (!options.acceptLabel.empty())
                dialog->SetOkButtonLabel(options.acceptLabel.c_str());

            std::vector<COMDLG_FILTERSPEC> filters;

            if (!options.filters.empty())
            {
                filters = BuildFilters(options.filters);
                dialog->SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
                dialog->SetFileTypeIndex(1);
            }

            if (!options.initialPath.empty())
            {
                IShellItem* folder = nullptr;

                const std::wstring widePath = options.initialPath.wstring();

                if (SUCCEEDED(SHCreateItemFromParsingName(
                    widePath.c_str(),
                    nullptr,
                    IID_PPV_ARGS(&folder))))
                {
                    dialog->SetFolder(folder);
                    folder->Release();
                }
            }
        }

        FileDialog::PickedFile PickedFileFromShellItem(IShellItem* item)
        {
            FileDialog::PickedFile picked;

            PWSTR filePath = nullptr;

            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &filePath)))
            {
                picked.path = std::filesystem::path(filePath);
                picked.displayName = WideToUtf8(picked.path.filename().wstring());
                CoTaskMemFree(filePath);
                return picked;
            }

            PWSTR displayName = nullptr;

            if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &displayName)))
            {
                picked.displayName = WideToUtf8(displayName);
                CoTaskMemFree(displayName);
            }

            return picked;
        }

        FileDialog::Result OpenDialogBlocking(const FileDialog::Options& options, bool folder)
        {
            ComInitializer com;

            if (!com.Succeeded())
                return { FileDialog::DialogResult::Failed, {} };

            IFileDialog* dialog = nullptr;

            HRESULT hr = CoCreateInstance(
                CLSID_FileOpenDialog,
                nullptr,
                CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&dialog)
            );

            if (FAILED(hr) || !dialog)
                return { FileDialog::DialogResult::Failed, {} };

            DWORD flags = 0;
            dialog->GetOptions(&flags);

            flags |= FOS_FORCEFILESYSTEM;

            if (folder)
                flags |= FOS_PICKFOLDERS;

            if (options.allowMultiSelect)
                flags |= FOS_ALLOWMULTISELECT;

            dialog->SetOptions(flags);
            ApplyOptions(dialog, options);

            hr = dialog->Show(nullptr);

            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
            {
                dialog->Release();
                return { FileDialog::DialogResult::Cancelled, {} };
            }

            if (FAILED(hr))
            {
                dialog->Release();
                return { FileDialog::DialogResult::Failed, {} };
            }

            FileDialog::Result result;
            result.status = FileDialog::DialogResult::Success;

            if (options.allowMultiSelect)
            {
                IFileOpenDialog* openDialog = nullptr;

                if (SUCCEEDED(dialog->QueryInterface(IID_PPV_ARGS(&openDialog))))
                {
                    IShellItemArray* items = nullptr;

                    if (SUCCEEDED(openDialog->GetResults(&items)))
                    {
                        DWORD count = 0;
                        items->GetCount(&count);

                        for (DWORD i = 0; i < count; ++i)
                        {
                            IShellItem* item = nullptr;

                            if (SUCCEEDED(items->GetItemAt(i, &item)))
                            {
                                result.files.emplace_back(PickedFileFromShellItem(item));
                                item->Release();
                            }
                        }

                        items->Release();
                    }

                    openDialog->Release();
                }
            }
            else
            {
                IShellItem* item = nullptr;

                if (SUCCEEDED(dialog->GetResult(&item)))
                {
                    result.files.emplace_back(PickedFileFromShellItem(item));
                    item->Release();
                }
            }

            dialog->Release();

            if (result.files.empty())
                result.status = FileDialog::DialogResult::Cancelled;

            return result;
        }
    }

    void FileDialog::OpenFileAsync(const Options& options, Callback callback)
    {
        if (callback)
            callback(OpenFileBlocking(options));
    }

    void FileDialog::OpenFilesAsync(const Options& options, Callback callback)
    {
        if (callback)
            callback(OpenFilesBlocking(options));
    }

    void FileDialog::OpenFolderAsync(const Options& options, Callback callback)
    {
        if (callback)
            callback(OpenFolderBlocking(options));
    }

    FileDialog::Result FileDialog::OpenFileBlocking(const Options& options)
    {
        Options copy = options;
        copy.allowMultiSelect = false;
        return OpenDialogBlocking(copy, false);
    }

    FileDialog::Result FileDialog::OpenFilesBlocking(const Options& options)
    {
        Options copy = options;
        copy.allowMultiSelect = true;
        return OpenDialogBlocking(copy, false);
    }

    FileDialog::Result FileDialog::OpenFolderBlocking(const Options& options)
    {
        Options copy = options;
        copy.allowMultiSelect = false;
        return OpenDialogBlocking(copy, true);
    }

    FileDialog::Result FileDialog::OpenFileBlocking()
    {
        return OpenFileBlocking(Options{});
    }

    FileDialog::Result FileDialog::OpenFilesBlocking()
    {
        return OpenFilesBlocking(Options{});
    }

    FileDialog::Result FileDialog::OpenFolderBlocking()
    {
        return OpenFolderBlocking(Options{});
    }

    bool FileDialog::IsBlockingSupported()
    {
        return true;
    }

    bool FileDialog::IsFolderPickerSupported()
    {
        return true;
    }
}

#endif