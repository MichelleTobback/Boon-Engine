#include "Asset/AssetPack/AssetPackReader.h"
#include "Asset/Runtime/BAssetFile.h"

#include "Core/FileSystem.h"

#include <cstring>

namespace Boon
{
    std::string AssetPackReader::NormalizePathKey(const std::filesystem::path& path)
    {
        std::string key = FileSystem::ToGenericString(FileSystem::NormalizeLexical(path));

        while (!key.empty() && key.front() == '/')
            key.erase(key.begin());

        return key;
    }

    bool AssetPackReader::Open(const std::filesystem::path& path)
    {
        m_Data.Clear();
        m_AssetPack.m_Entries.clear();
        m_RuntimePathToHandle.clear();

        m_Data = FileSystem::ReadBytes(path);
        if (m_Data.Empty())
            return false;

        if (!ReadBytes(0, sizeof(m_AssetPack.m_Header), &m_AssetPack.m_Header))
            return false;

        if (m_AssetPack.m_Header.magic != 0x424F4F4E)
            return false;

        if (m_AssetPack.m_Header.registryOffset + m_AssetPack.m_Header.registrySize > m_Data.Size())
            return false;

        Buffer registryData{};
        registryData.Resize(static_cast<size_t>(m_AssetPack.m_Header.registrySize));

        if (!ReadBytes(
            m_AssetPack.m_Header.registryOffset,
            m_AssetPack.m_Header.registrySize,
            registryData.Data()))
        {
            return false;
        }

        size_t cursor = 0;

        for (uint16_t i = 0; i < m_AssetPack.m_Header.assetCount; ++i)
        {
            if (cursor + sizeof(UUID) + sizeof(AssetType) + sizeof(uint64_t) * 2 > registryData.Size())
                return false;

            UUID id{};
            std::memcpy(&id, registryData.Data() + cursor, sizeof(UUID));
            cursor += sizeof(UUID);

            AssetType type{};
            std::memcpy(&type, registryData.Data() + cursor, sizeof(AssetType));
            cursor += sizeof(AssetType);

            uint64_t offset = 0;
            uint64_t size = 0;

            std::memcpy(&offset, registryData.Data() + cursor, sizeof(uint64_t));
            cursor += sizeof(uint64_t);

            std::memcpy(&size, registryData.Data() + cursor, sizeof(uint64_t));
            cursor += sizeof(uint64_t);

            std::string runtimePath{};

            if (m_AssetPack.m_Header.version >= 2)
            {
                if (cursor + sizeof(uint32_t) > registryData.Size())
                    return false;

                uint32_t pathLength = 0;
                std::memcpy(&pathLength, registryData.Data() + cursor, sizeof(uint32_t));
                cursor += sizeof(uint32_t);

                if (cursor + pathLength > registryData.Size())
                    return false;

                if (pathLength > 0)
                {
                    runtimePath.assign(
                        reinterpret_cast<const char*>(registryData.Data() + cursor),
                        pathLength);

                    cursor += pathLength;
                }
            }

            if (offset + size > m_Data.Size())
                return false;

            PackedAssetEntry entry{};
            entry.id = id;
            entry.type = type;
            entry.dataOffset = offset;
            entry.dataSize = size;
            entry.runtimePath = runtimePath;

            m_AssetPack.m_Entries[id] = entry;

            if (!runtimePath.empty())
                m_RuntimePathToHandle[NormalizePathKey(runtimePath)] = id;
        }

        return true;
    }

    bool AssetPackReader::ReadAsset(const std::filesystem::path& runtimePath, Buffer& outBuffer, AssetMeta& outMeta)
    {
        auto it = m_RuntimePathToHandle.find(NormalizePathKey(runtimePath));
        if (it == m_RuntimePathToHandle.end())
            return false;

        return ReadAsset(it->second, outBuffer, outMeta);
    }

    bool AssetPackReader::ReadAsset(AssetHandle handle, Buffer& outBuffer, AssetMeta& outMeta)
    {
        auto it = m_AssetPack.m_Entries.find(handle);
        if (it == m_AssetPack.m_Entries.end())
            return false;

        const PackedAssetEntry& entry = it->second;

        outMeta = {};
        outMeta.uuid = handle;
        outMeta.type = entry.type;
        outMeta.runtimePath = entry.runtimePath;

        outBuffer.Clear();

        if (entry.dataSize == 0)
            return true;

        Buffer packedData{};
        packedData.Resize(static_cast<size_t>(entry.dataSize));

        if (!ReadBytes(entry.dataOffset, entry.dataSize, packedData.Data()))
            return false;

        if (packedData.Size() >= sizeof(BAssetFile::Header))
        {
            BAssetFile::Header header{};
            std::memcpy(&header, packedData.Data(), sizeof(BAssetFile::Header));

            if (header.magic == BAssetFile::Magic && header.version == BAssetFile::Version)
            {
                outMeta.uuid = AssetHandle(header.uuid);
                outMeta.type = static_cast<AssetType>(header.type);

                const size_t payloadSize = static_cast<size_t>(header.payloadSize);
                if (sizeof(BAssetFile::Header) + payloadSize > packedData.Size())
                    return false;

                outBuffer.Resize(payloadSize);

                if (payloadSize > 0)
                {
                    std::memcpy(
                        outBuffer.Data(),
                        packedData.Data() + sizeof(BAssetFile::Header),
                        payloadSize);
                }

                return true;
            }
        }

        outBuffer = std::move(packedData);
        return true;
    }

    bool AssetPackReader::ReadBytes(uint64_t offset, uint64_t size, void* outBuffer) const
    {
        if (!outBuffer)
            return false;

        if (offset + size > m_Data.Size())
            return false;

        if (size == 0)
            return true;

        std::memcpy(
            outBuffer,
            m_Data.Data() + static_cast<size_t>(offset),
            static_cast<size_t>(size));

        return true;
    }
}