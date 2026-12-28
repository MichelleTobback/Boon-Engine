#include "Assets/AssetReferences.h"
#include "Scene/SceneSerializer.h"
#include "Reflection/BClass.h"
#include <fstream>
#include <algorithm>
#include <nlohmann/json.hpp>

using namespace Boon;
using json = nlohmann::json;

namespace BoonEditor
{
    namespace {
        void AddUnique(std::vector<AssetHandle>& v, AssetHandle h)
        { if (h.IsValid() && std::find(v.begin(), v.end(), h) == v.end()) v.push_back(h); }

        void ScanObject(const json& object, std::vector<AssetHandle>& out,
                        AssetDatabase& db, std::vector<std::string>& errors)
        {
            if (!object.is_object()) return;
            if (auto objects = object.find("objects"); objects != object.end() && objects->is_array()) {
                for (const auto& child : *objects) ScanObject(child, out, db, errors);
                return;
            }
            if (auto prefab = object.find("prefab"); prefab != object.end() && prefab->is_object()) {
                auto link = prefab->find("asset");
                if (link != prefab->end() && link->is_number_unsigned())
                    AddUnique(out, AssetHandle(link->get<uint64_t>()));
            }
            // These are the deliberately non-reflected arrays emitted by the
            // scene serializer. Object UUIDs and prefab instance IDs are never
            // considered references.
            auto slots = object.find("MaterialSlots");
            if (slots != object.end() && slots->is_array())
                for (const auto& value : *slots)
                    if (value.is_number_unsigned()) AddUnique(out, AssetHandle(value.get<uint64_t>()));

            auto components = object.find("components");
            if (components == object.end() || !components->is_object()) return;
            for (auto it = components->begin(); it != components->end(); ++it)
            {
                if (!it.value().is_object()) continue;
                const auto& component = it.value();
                if (auto slots = component.find("MaterialSlots"); slots != component.end() && slots->is_array())
                    for (const auto& value : *slots)
                        if (value.is_number_unsigned()) AddUnique(out, AssetHandle(value.get<uint64_t>()));
                auto id = component.find("id");
                const BClass* cls = id != component.end() && id->is_number_unsigned()
                    ? BClassRegistry::Get().Find(id->get<uint32_t>()) : nullptr;
                if (!cls) continue;
                cls->ForEachProperty([&](const BProperty& prop) {
                    if (prop.typeId != BTypeId::AssetRef) return;
                    auto value = component.find(prop.name);
                    if (value != component.end() && value->is_number_unsigned())
                        AddUnique(out, AssetHandle(value->get<uint64_t>()));
                    else if (value != component.end() && value->is_string()) {
                        auto h = db.GetHandle(value->get<std::string>());
                        if (h.IsValid()) AddUnique(out, h);
                        else if (!value->get<std::string>().empty()) errors.push_back("Unknown asset path " + value->get<std::string>());
                    }
                });
            }
        }
    }

    void AssetReferences::Rebuild(AssetDatabase& db)
    {
        m_Dependencies.clear(); m_Users.clear(); m_Missing.clear(); Errors.clear();
        const auto& registry = db.GetLibrary().GetRegistry().GetAll();
        for (const auto& [handle, meta] : registry) {
            auto& deps = m_Dependencies[handle];
            for (auto dep : meta.dependencies) AddUnique(deps, dep);
            const auto source = db.GetSourcePath(handle);
            if (!source.empty() && (meta.type == AssetType::Scene || meta.type == AssetType::Prefab ||
                meta.type == AssetType::SpriteAtlas || meta.type == AssetType::Tilemap))
            {
                try
                {
                    std::ifstream file(source);
                    if (!file) throw std::runtime_error("Unable to open source");
                    json doc;
                    file >> doc;
                    if (meta.type == AssetType::SpriteAtlas || meta.type == AssetType::Tilemap)
                    {
                        const auto key = meta.type == AssetType::SpriteAtlas ? "texture" : "atlas";
                        const auto path = doc.value(key,std::string{});
                        if (!path.empty())
                        {
                            auto target = db.GetHandle(path);
                            if (target.IsValid()) AddUnique(deps,target);
                            else Errors.push_back(source.string() + " references missing " + path);
                        }
                    }
                    else ScanObject(doc, deps, db, Errors);
                }
                catch (const std::exception& e) { Errors.push_back(source.string() + ": " + e.what()); }
            }
            for (auto dep : deps) {
                m_Users[dep].push_back(handle);
                if (!registry.contains(dep) || (!db.GetSourcePath(dep).empty() && !std::filesystem::exists(db.GetSourcePath(dep))))
                    AddUnique(m_Missing, dep);
            }
        }
    }

    std::vector<AssetHandle> AssetReferences::Dependencies(AssetHandle a) const
    { auto i=m_Dependencies.find(a); return i==m_Dependencies.end()?std::vector<AssetHandle>{}:i->second; }
    std::vector<AssetHandle> AssetReferences::Users(AssetHandle a) const
    { auto i=m_Users.find(a); return i==m_Users.end()?std::vector<AssetHandle>{}:i->second; }
    std::vector<AssetHandle> AssetReferences::Missing() const { return m_Missing; }
}
