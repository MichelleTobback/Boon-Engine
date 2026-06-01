#include "Core/FileDialog.h"

#if !defined(_WIN32)

namespace Boon
{
    namespace
    {
        FileDialog::Result Unsupported()
        {
            return { FileDialog::DialogResult::Unsupported, {} };
        }
    }

    void FileDialog::OpenFileAsync(const Options&, Callback callback)
    {
        if (callback)
            callback(Unsupported());
    }

    void FileDialog::OpenFilesAsync(const Options&, Callback callback)
    {
        if (callback)
            callback(Unsupported());
    }

    void FileDialog::OpenFolderAsync(const Options&, Callback callback)
    {
        if (callback)
            callback(Unsupported());
    }

    FileDialog::Result FileDialog::OpenFileBlocking(const Options&)
    {
        return Unsupported();
    }

    FileDialog::Result FileDialog::OpenFilesBlocking(const Options&)
    {
        return Unsupported();
    }

    FileDialog::Result FileDialog::OpenFolderBlocking(const Options&)
    {
        return Unsupported();
    }

    FileDialog::Result FileDialog::OpenFileBlocking()
    {
        return Unsupported();
    }

    FileDialog::Result FileDialog::OpenFilesBlocking()
    {
        return Unsupported();
    }

    FileDialog::Result FileDialog::OpenFolderBlocking()
    {
        return Unsupported();
    }

    bool FileDialog::IsBlockingSupported()
    {
        return false;
    }

    bool FileDialog::IsFolderPickerSupported()
    {
        return false;
    }
}

#endif