#pragma once
#include "Assets/Importer/AssetImporter.h"
#include "Asset/MeshAsset.h"
#include "Asset/Runtime/BAssetFile.h"
#include <fstream>
#include <sstream>
#include <charconv>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <BoonDebug/Logger.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include "Assets/Importer/SkeletonImporter.h"
#include "Assets/Importer/ModelMaterialImporter.h"

namespace Boon
{
    class MeshImporter final : public AssetImporter
    {
    public:
        using AssetType = MeshAsset;
        void SetRegistry(AssetImporterRegistry* registry) { m_Registry = registry; }
        bool ImportToBAsset(AssetLibrary& assets, const std::filesystem::path& sourcePath,
            const std::filesystem::path& exportPath, AssetMeta& meta) override
        {
            std::string extension = sourcePath.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            meta.dependencies.clear();
            bool materialObj = false;
            if (extension == ".obj")
            {
                std::ifstream obj(sourcePath);
                std::string line;
                while (std::getline(obj, line))
                {
                    std::istringstream input(line);
                    std::string tag;
                    if ((input >> tag) && tag == "mtllib") { materialObj = true; break; }
                }
            }
            if (materialObj || extension == ".fbx" || extension == ".gltf" || extension == ".glb")
            {
                Assimp::Importer importer;
                const aiScene* scene = importer.ReadFile(sourcePath.string(),
                    aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_CalcTangentSpace);
                if (!scene || !scene->HasMeshes())
                {
                    BOON_LOG_ERROR("Cannot import {}: {}", sourcePath.string(), importer.GetErrorString());
                    return false;
                }
                bool animated = scene->HasAnimations();
                for (unsigned i = 0; i < scene->mNumMeshes; ++i) animated |= scene->mMeshes[i]->HasBones();
                if (!animated) scene = importer.ApplyPostProcessing(aiProcess_PreTransformVertices);
                if (!scene || !scene->mRootNode || !scene->HasMeshes()) return false;
                using Instance = std::pair<unsigned, const aiNode*>;
                std::vector<Instance> instances;
                auto collect = [&](auto& self, const aiNode* node) -> void {
                    for (unsigned i = 0; i < node->mNumMeshes; ++i)
                    {
                        unsigned index = node->mMeshes[i];
                        const auto* mesh = scene->mMeshes[index];
                        if (mesh->HasPositions() && (mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE))
                            instances.emplace_back(index, node);
                    }
                    for (unsigned i = 0; i < node->mNumChildren; ++i) self(self, node->mChildren[i]);
                };
                collect(collect, scene->mRootNode);
                if (instances.size() > 65536) return false;
                MeshAsset asset(meta.uuid);
                std::unordered_map<unsigned, uint32_t> slots;
                auto shader = assets.Load<ShaderAsset>("shaders/Mesh.bsl").Handle();
                // Batch import uses separate engine and project manifests.
                if (!shader.IsValid()) shader = AssetHandle(8031201); // Mesh.bsl.meta
                auto& indices = asset.m_Indices;
                auto vector = [](const aiVector3D& v) { return glm::vec3(v.x, v.y, v.z); };
                const auto finite = [](glm::vec3 v) {
                    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
                };
                bool hasNormals = false, hasUVs = false, hasTangents = false;
                for (const auto& [meshIndex, owner] : instances)
                {
                    const aiMesh* mesh = scene->mMeshes[meshIndex];
                    const auto first = static_cast<uint32_t>(indices.size());
                    const uint32_t base = static_cast<uint32_t>(asset.m_Positions.size() / 3);
                    if (mesh->mNumVertices > 10000000u - base) return false;
                    hasNormals |= mesh->HasNormals();
                    hasUVs |= mesh->HasTextureCoords(0);
                    hasTangents |= mesh->HasTangentsAndBitangents();
                    for (unsigned i = 0; i < mesh->mNumVertices; ++i)
                    {
                        auto p = vector(mesh->mVertices[i]);
                        auto n = mesh->HasNormals() ? vector(mesh->mNormals[i]) : glm::vec3(0);
                        auto uv = mesh->HasTextureCoords(0) ? vector(mesh->mTextureCoords[0][i]) : glm::vec3(0);
                        auto t = mesh->HasTangentsAndBitangents() ? vector(mesh->mTangents[i]) : glm::vec3(0);
                        auto b = mesh->HasTangentsAndBitangents() ? vector(mesh->mBitangents[i]) : glm::vec3(0);
                        if (!finite(p) || !finite(n) || !finite(uv) || !finite(t) || !finite(b)) return false;
                        if (glm::dot(n, n) < 1e-12f) n = glm::vec3(0, 1, 0);
                        else n = glm::normalize(n);
                        t -= n * glm::dot(n, t);
                        if (glm::dot(t, t) < 1e-12f)
                        {
                            const glm::vec3 axis = std::abs(n.y) < .9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
                            t = glm::normalize(glm::cross(axis, n));
                            b = glm::cross(n, t);
                        }
                        else t = glm::normalize(t);
                        const float sign = glm::dot(glm::cross(n,t), b) < 0.f ? -1.f : 1.f;
                        asset.m_Positions.insert(asset.m_Positions.end(), {p.x, p.y, p.z});
                        asset.m_Normals.insert(asset.m_Normals.end(), {n.x, n.y, n.z});
                        asset.m_UVs.insert(asset.m_UVs.end(), {uv.x, uv.y});
                        asset.m_Tangents.insert(asset.m_Tangents.end(), {t.x, t.y, t.z, sign});
                    }
                    for (unsigned i = 0; i < mesh->mNumFaces; ++i)
                    {
                        const aiFace& face = mesh->mFaces[i];
                        if (face.mNumIndices != 3) continue;
                        if (indices.size() >= 30000000u) return false;
                        for (unsigned j = 0; j < 3; ++j)
                        {
                            if (face.mIndices[j] >= mesh->mNumVertices) return false;
                            indices.push_back(base + face.mIndices[j]);
                        }
                    }
                    if (indices.size() == first || mesh->mMaterialIndex >= scene->mNumMaterials) return false;
                    auto [slot, added] = slots.try_emplace(mesh->mMaterialIndex, uint32_t(slots.size()));
                    if (added)
                    {
                        if (slots.size() > 4096) return false;
                        auto name = scene->mMaterials[mesh->mMaterialIndex]->GetName();
                        asset.m_MaterialSlots.push_back({name.length ? name.C_Str() : "Material " + std::to_string(slot->second)});
                    }
                    asset.m_Sections.push_back({first, uint32_t(indices.size()) - first, slot->second});
                }
                if (indices.empty()) return false;
                if (animated && !ImportSkeleton(*scene, instances, asset.m_Skeleton))
                {
                    BOON_LOG_ERROR("Invalid rig or more than 128 palette entries in {}", sourcePath.string());
                    return false;
                }
                if (m_Registry)
                {
                    meta.dependencies.resize(slots.size(), UUID::Null);
                    for (auto [index, slot] : slots)
                    {
                        auto handle = ImportModelMaterial(*scene, index, sourcePath, shader, *m_Registry);
                        if (!handle.IsValid()) return false;
                        asset.m_MaterialSlots[slot].Material = meta.dependencies[slot] = handle;
                    }
                }
                if (!hasNormals) asset.m_Normals.clear();
                if (!hasUVs) asset.m_UVs.clear();
                if (!hasTangents) asset.m_Tangents.clear();
                return BAssetFile::Write(exportPath, meta, AssetSerializer<MeshAsset>::Serialize(&asset));
            }
            std::ifstream file(sourcePath);
            if (!file) return false;
            std::vector<glm::vec3> positions;
            std::vector<uint32_t> indices;
            std::string line;
            while (std::getline(file, line))
            {
                std::istringstream stream(line);
                std::string tag;
                if (!(stream >> tag) || tag[0] == '#') continue;
                if (tag == "v")
                {
                    glm::vec3 p{};
                    if (!(stream >> p.x >> p.y >> p.z) || positions.size() >= 10000000u ||
                        !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
                    positions.push_back(p);
                }
                else if (tag == "f")
                {
                    // Fan triangulation for convex faces. Only position indices
                    // are consumed, since the current shader uses face normals.
                    std::string ref;
                    uint32_t first = 0, previous = 0, count = 0;
                    while (stream >> ref)
                    {
                        if (ref[0] == '#') break;
                        auto token = std::string_view(ref).substr(0, ref.find('/'));
                        int index = 0;
                        const auto end = token.data() + token.size();
                        auto [ptr, error] = std::from_chars(token.data(), end, index);
                        if (error != std::errc{} || ptr != end || index == 0) return false;
                        index = index > 0 ? index - 1 : static_cast<int>(positions.size()) + index;
                        if (index < 0 || static_cast<size_t>(index) >= positions.size()) return false;
                        if (!count) first = index;
                        if (count >= 2)
                        {
                            if (indices.size() >= 30000000u) return false;
                            indices.insert(indices.end(), {first, previous, static_cast<uint32_t>(index)});
                        }
                        previous = index;
                        ++count;
                    }
                    if (count < 3) return false;
                }
            }
            if (positions.empty() || indices.empty()) return false;
            MeshAsset asset(meta.uuid);
            asset.m_Positions.reserve(positions.size() * 3);
            for (const auto& p : positions)
                asset.m_Positions.insert(asset.m_Positions.end(), {p.x, p.y, p.z});
            asset.m_Indices = std::move(indices);
            return BAssetFile::Write(exportPath, meta, AssetSerializer<MeshAsset>::Serialize(&asset));
        }
        std::vector<std::string> GetExtensions() const override { return { ".obj", ".fbx", ".gltf", ".glb" }; }
    private:
        AssetImporterRegistry* m_Registry = nullptr;
    };
}
