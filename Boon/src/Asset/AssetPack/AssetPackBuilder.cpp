#include "Asset/AssetPack/AssetPackBuilder.h"

#include "Core/FileSystem.h"

#include <cstring>

namespace Boon
{
    namespace
    {
        static constexpr uint32_t AssetPackMagic = 0x424F4F4E;
        static constexpr uint32_t AssetPackVersion = 2;
    }

    AssetPackBuilder::AssetPackBuilder(const std::filesystem::path& outputPath)
        : m_OutputPath(FileSystem::Normalize(outputPath))
    {
    }

    AssetPackBuilder::AssetPackBuilder(const std::string& outputPath)
        : AssetPackBuilder(std::filesystem::path(outputPath))
    {
    }

    void AssetPackBuilder::AddAsset(UUID id, AssetType type, const Buffer& data)
    {
        AddAsset(id, type, {}, data);
    }

    void AssetPackBuilder::AddAsset(
        UUID id,
        AssetType type,
        const std::filesystem::path& runtimePath,
        const Buffer& data)
    {
        if (!id.IsValid() || type == AssetType::None)
            return;

        Entry entry{};
        entry.id = id;
        entry.type = type;
        entry.runtimePath = FileSystem::NormalizeLexical(runtimePath);
        entry.data = data;

        m_Entries.push_back(std::move(entry));
    }

    bool AssetPackBuilder::Build()
    {
        if (m_OutputPath.empty())
            return false;

        if (m_Entries.size() > UINT16_MAX)
            return false;

        AssetPackHeader header{};
        header.magic = AssetPackMagic;
        header.version = AssetPackVersion;
        header.assetCount = static_cast<uint16_t>(m_Entries.size());
        header.registryOffset = sizeof(AssetPackHeader);

        Buffer registryBuffer;
        std::vector<uint64_t> offsets;
        offsets.resize(m_Entries.size(), 0);

        for (const auto& entry : m_Entries)
        {
            const std::string runtimePath =
                FileSystem::ToGenericString(entry.runtimePath);

            const uint32_t pathLength =
                static_cast<uint32_t>(runtimePath.size());

            registryBuffer.Write(entry.id);
            registryBuffer.Write(entry.type);

            const uint64_t offset = 0;
            const uint64_t size = static_cast<uint64_t>(entry.data.Size());

            registryBuffer.Write(offset);
            registryBuffer.Write(size);
            registryBuffer.Write(pathLength);

            if (pathLength > 0)
                registryBuffer.WriteRaw(runtimePath.data(), pathLength);
        }

        header.registrySize = static_cast<uint64_t>(registryBuffer.Size());

        Buffer output;
        output.Reserve(
            sizeof(AssetPackHeader) +
            registryBuffer.Size());

        output.Write(header);
        output.Append(registryBuffer);

        for (size_t i = 0; i < m_Entries.size(); ++i)
        {
            offsets[i] = static_cast<uint64_t>(output.Size());
            output.Append(m_Entries[i].data);
        }

        size_t cursor = sizeof(AssetPackHeader);

        for (size_t i = 0; i < m_Entries.size(); ++i)
        {
            cursor += sizeof(UUID);
            cursor += sizeof(AssetType);

            const uint64_t offset = offsets[i];

            std::memcpy(
                output.DataAt(cursor),
                &offset,
                sizeof(uint64_t));

            cursor += sizeof(uint64_t);

            cursor += sizeof(uint64_t);

            uint32_t pathLength = 0;
            std::memcpy(
                &pathLength,
                output.DataAt(cursor),
                sizeof(uint32_t));

            cursor += sizeof(uint32_t);
            cursor += pathLength;
        }

        return FileSystem::WriteBytes(m_OutputPath, output);
    }
}