#include "Asset/Runtime/BAssetFile.h"

#include "Core/FileSystem.h"

namespace Boon
{
    bool BAssetFile::Write(
        const std::filesystem::path& path,
        const AssetMeta& meta,
        const Buffer& payload)
    {
        if (!meta.IsValid())
            return false;

        if (path.has_parent_path())
            FileSystem::CreateFolders(FileSystem::ParentPath(path));

        Buffer fileBuffer;
        fileBuffer.Reserve(sizeof(Header) + payload.Size());

        Header header{};
        header.type = static_cast<uint32_t>(meta.type);
        header.uuid = static_cast<uint64_t>(meta.uuid);
        header.payloadSize = static_cast<uint64_t>(payload.Size());

        fileBuffer.Write(header);

        if (!payload.Empty())
            fileBuffer.Append(payload);

        return FileSystem::WriteBytes(path, fileBuffer);
    }

    bool BAssetFile::Read(
        const std::filesystem::path& path,
        AssetMeta& outMeta,
        Buffer& outPayload)
    {
        Buffer fileBuffer = FileSystem::ReadBytes(path);

        if (fileBuffer.Size() < sizeof(Header))
            return false;

        size_t offset = 0;

        const Header header = fileBuffer.Read<Header>(offset);

        if (header.magic != Magic)
            return false;

        if (header.version != Version)
            return false;

        if (fileBuffer.Size() < sizeof(Header) + header.payloadSize)
        {
            return false;
        }

        outMeta = {};
        outMeta.uuid = AssetHandle(header.uuid);
        outMeta.type = static_cast<AssetType>(header.type);
        outMeta.runtimePath = FileSystem::Normalize(path);

        outPayload.Clear();
        outPayload.Resize(static_cast<size_t>(header.payloadSize));

        if (header.payloadSize > 0)
        {
            fileBuffer.ReadRaw(
                outPayload.Data(),
                static_cast<size_t>(header.payloadSize),
                offset);
        }

        return true;
    }
}