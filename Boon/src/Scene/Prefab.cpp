#include "Scene/Prefab.h"
#include "Scene/SceneSerializer.h"
#include "Asset/PrefabAsset.h"
#include "Asset/AssetRef.h"
#include "Component/SceneComponent.h"
#include "BoonDebug/Logger.h"
#include <nlohmann/json.hpp>
#include <unordered_set>
#include <algorithm>

namespace Boon
{
    namespace
    {
        using Json = nlohmann::json;
        using IDs = std::unordered_map<uint64_t, uint64_t>;
        constexpr auto Hierarchy = "scene component";
        constexpr uint32_t None = uint32_t(GameObjectID(NullGameObject));

        Json* Find(Json& doc, uint64_t uuid)
        {
            for (auto& obj : doc.at("objects"))
                if (obj.at("uuid") == uuid) return &obj;
            return nullptr;
        }

        Json Properties(const Json& object)
        {
            auto values = object.at("components");
            values.erase(Hierarchy);
            // UUIDs are authoritative. EnTT generations change when copying an object.
            for (auto& component : values)
                for (auto& value : component)
                    if (value.is_object() && value.contains("uuid")) value.erase("object");
            return values;
        }

        void RemapProperties(Json& components, const IDs& ids, bool portable)
        {
            for (auto& component : components)
                for (auto& value : component)
                    if (value.is_object() && value.contains("uuid"))
                    {
                        const auto it = ids.find(value.at("uuid").get<uint64_t>());
                        if (it != ids.end()) value["uuid"] = it->second;
                        else if (portable) value["uuid"] = 0;
                        value.erase("object");
                    }
        }

        void Remap(Json& link, const IDs& ids)
        {
            for (auto& item : link.at("nodes"))
            {
                auto it = ids.find(item.at("instance").get<uint64_t>());
                if (it != ids.end()) item["instance"] = it->second;
                RemapProperties(item.at("base"), ids, false);
            }
        }

        // A three-way merge keeps changed properties and local component edits.
        // Arrays (e.g. vectors and material slots) are one reflected property.
        Json Merge(const Json& base, const Json& local, const Json& source)
        {
            if (local == base) return source;
            if (!base.is_object() || !local.is_object() || !source.is_object()) return local;
            Json result = local;
            for (const auto& [key, value] : base.items())
            {
                if (!local.contains(key)) continue;
                if (source.contains(key)) result[key] = Merge(value, local.at(key), source.at(key));
                else if (local.at(key) == value) result.erase(key);
            }
            for (const auto& [key, value] : source.items())
                if (!base.contains(key) && !local.contains(key)) result[key] = value;
            return result;
        }

        Json Template(AssetHandle handle)
        {
            auto* asset = AssetRef<PrefabAsset>(handle).Get();
            return asset && asset->GetInstance() ? Json::parse(asset->GetInstance()->Document) : Json();
        }

        // Nodes added to a template after a scene was saved must receive the
        // same UUID on every peer before NetScene registers static objects.
        uint64_t ChildId(uint64_t parent, uint64_t source)
        {
            uint64_t value = parent;
            for (int i = 0; i != 8; ++i)
            {
                value ^= (source >> (i * 8)) & 255;
                value *= 1099511628211ull;
            }
            return value;
        }

        struct Allocator
        {
            std::unordered_set<uint32_t> Occupied;
            std::unordered_set<uint64_t> UUIDs;
            uint32_t Next = 0;

            explicit Allocator(const Json& doc)
            {
                for (auto& obj : doc.at("objects"))
                {
                    Occupied.insert(entt::to_entity(obj.at("id").get<GameObjectID>()));
                    UUIDs.insert(obj.at("uuid").get<uint64_t>());
                }
            }

            uint32_t Entity()
            {
                while (Occupied.contains(Next)) ++Next;
                if (Next >= entt::entt_traits<GameObjectID>::entity_mask)
                    throw std::runtime_error("Prefab exceeds entity capacity");
                return Next++;
            }

            uint64_t Child(uint64_t root, uint64_t source)
            {
                uint64_t uuid = ChildId(root, source);
                while (!uuid || !UUIDs.insert(uuid).second) ++uuid;
                return uuid;
            }
        };

        // Resolve outer templates first, then any nested instances. Existing
        // objects retain their IDs so outside references keep pointing at them.
        void Expand(Json& doc, uint64_t rootId, const Json& source, uint64_t asset,
                    Allocator& alloc, bool revert, bool create)
        {
            Json* root = Find(doc, rootId);
            const uint64_t templateRoot = source.at("root");
            IDs mapping, entities;
            std::unordered_map<uint64_t, Json> before;
            if (root && root->contains("prefab"))
                for (auto& item : root->at("prefab").at("nodes"))
                {
                    const uint64_t id = item.at("source");
                    mapping[id] = item.at("instance");
                    before.emplace(id, item);
                }
            mapping[templateRoot] = rootId;
            std::unordered_set<uint64_t> current;
            for (auto& obj : source.at("objects"))
            {
                const uint64_t key = obj.at("uuid");
                current.insert(key);
                if (!mapping.contains(key)) mapping[key] = alloc.Child(rootId, key);
                auto* existing = Find(doc, mapping.at(key));
                entities[obj.at("id").get<uint32_t>()] = existing ? existing->at("id").get<uint32_t>() : alloc.Entity();
            }
            Json link = {{"asset", asset}, {"nodes", Json::array()}};
            for (auto& obj : source.at("objects"))
            {
                uint64_t key = obj.at("uuid"), uuid = mapping.at(key);
                auto* existing = Find(doc, uuid);
                auto values = Properties(obj);
                RemapProperties(values, mapping, true);
                const auto& tree = obj.at("components").at(Hierarchy);
                const uint32_t parent = tree.at("parent");
                const uint32_t target = parent == None ? None : uint32_t(entities.at(parent));
                Json item = {{"source", key}, {"instance", uuid}, {"base", values}, {"parent", target}};
                link["nodes"].push_back(item);
                if (!existing && !revert && before.contains(key)) continue; // locally deleted
                Json out = existing ? *existing : obj;
                out["uuid"] = uuid;
                out["id"] = entities.at(obj.at("id").get<uint32_t>());
                auto hierarchy = tree;
                hierarchy["parent"] = target;
                hierarchy["children"] = Json::array();
                for (auto& child : tree.at("children"))
                    hierarchy["children"].push_back(entities.at(child.get<uint32_t>()));
                if (existing)
                {
                    if (!existing->at("components").contains(Hierarchy))
                        (*existing)["components"][Hierarchy] = {{"parent", None}, {"children", Json::array()}, {"id", 0}};
                    const auto& local = Properties(*existing);
                    const auto& oldTree = existing->at("components").at(Hierarchy);
                    if (before.contains(key) && !revert)
                    {
                        auto& old = before.at(key);
                        values = Merge(old.at("base"), local, values);
                        if (old.at("parent") != oldTree.at("parent")) hierarchy["parent"] = oldTree.at("parent");
                    }
                    if (key == templateRoot)
                    {
                        hierarchy["parent"] = oldTree.at("parent");
                        if (local.contains("TransformComponent")) values["TransformComponent"] = local.at("TransformComponent");
                    }
                }
                out["components"] = std::move(values);
                out["components"][Hierarchy] = std::move(hierarchy);
                if (key != templateRoot && (!existing || revert))
                {
                    out.erase("prefab");
                    if (obj.contains("prefab"))
                    {
                        auto nested = obj.at("prefab");
                        Remap(nested, mapping);
                        out["prefab"] = std::move(nested);
                    }
                }
                if (existing) *existing = std::move(out);
                else doc["objects"].push_back(std::move(out));
            }
            if (!create)
            {
                std::unordered_set<uint64_t> removed;
                for (auto& [key, item] : before)
                    if (!current.contains(key) && mapping.at(key) != rootId) removed.insert(mapping.at(key));
                auto& objects = doc.at("objects");
                objects.erase(std::remove_if(objects.begin(), objects.end(), [&](const Json& o) {
                    return removed.contains(o.at("uuid").get<uint64_t>());
                }), objects.end());
            }
            (*Find(doc, rootId))["prefab"] = std::move(link);
        }

        void RepairHierarchy(Json& doc)
        {
            std::unordered_map<uint32_t,Json*> trees;
            for (auto& obj : doc.at("objects"))
            {
                if (!obj.at("components").contains(Hierarchy)) continue;
                trees[obj.at("id").get<uint32_t>()] = &obj["components"][Hierarchy];
            }
            for (auto& [id, tree] : trees)
            {
                auto& parent = tree->at("parent");
                if (parent != None && !trees.contains(parent.get<uint32_t>())) parent = None;
                auto& children = (*tree)["children"];
                if (!children.is_array()) children = Json::array();
                children.erase(std::remove_if(children.begin(), children.end(), [&](const Json& child) {
                    const auto it = trees.find(child.get<uint32_t>());
                    return it == trees.end() || it->second->at("parent") != id;
                }), children.end());
            }
            for (auto& [id, tree] : trees)
            {
                auto parent = tree->at("parent").get<uint32_t>();
                if (parent == None) continue;
                auto& siblings = (*trees.at(parent))["children"];
                if (std::find(siblings.begin(), siblings.end(), id) == siblings.end()) siblings.push_back(id);
            }
        }
    }

    PrefabAsset* AssetSerializer<PrefabAsset>::Load(Buffer& buffer, const AssetMeta& meta)
    try
    {
        if (!buffer.Size() || buffer.Size() > 64 * 1024 * 1024) return nullptr;
        auto doc = Json::parse(buffer.Data(), buffer.Data() + buffer.Size());
        SceneSerializer::Validate(doc);
        auto* root = Find(doc, doc.at("root").get<uint64_t>());
        if (!root || root->contains("prefab") || doc.at("objects").size() > 65536) return nullptr;
        auto result = std::make_unique<PrefabAsset>(meta.uuid);
        std::unordered_set<uint64_t> deps;
        for (auto& obj : doc.at("objects"))
        {
            auto& components = obj.at("components");
            const auto& tree = components.at(Hierarchy);
            if ((tree.at("parent") == None) != (&obj == root) || !tree.at("children").is_array()) return nullptr;
            if (obj.contains("prefab"))
            {
                auto& nested = obj.at("prefab");
                const uint64_t asset = nested.at("asset");
                if (!asset || asset == uint64_t(meta.uuid) || !nested.at("nodes").is_array()) return nullptr;
                deps.insert(asset);
            }
            for (auto& component : components)
                if (!component.at("id").is_number_unsigned()) return nullptr;
        }
        if (doc.contains("dependencies"))
            for (auto& handle : doc.at("dependencies")) deps.insert(handle.get<uint64_t>());
        for (auto uuid : deps) if (uuid) result->m_Dependencies.emplace_back(uuid);
        result->m_Prefab = std::make_shared<Prefab>(doc.dump());
        return result.release();
    }
    catch (const std::exception&) { return nullptr; }

    Buffer AssetSerializer<PrefabAsset>::Serialize(PrefabAsset* asset)
    {
        Buffer buffer;
        if (!asset || !asset->m_Prefab) return buffer;
        const auto& text = asset->m_Prefab->Document;
        buffer.WriteRaw(text.data(), text.size());
        return buffer;
    }

    std::string Prefab::RemapLink(const std::string& text, const IDs& ids)
    {
        Json link = Json::parse(text);
        Remap(link, ids);
        return link.dump();
    }

    AssetHandle Prefab::Source(GameObject root)
    {
        if (!root.IsValid()) return UUID::Null;
        const auto& link = root.GetComponent<SceneComponent>().PrefabLink;
        if (link.empty()) return UUID::Null;
        const auto data = Json::parse(link, nullptr, false);
        return data.is_object() ? UUID(data.value("asset", uint64_t(0))) : UUID::Null;
    }

    std::string Prefab::Capture(GameObject root)
    {
        if (!root.IsValid()) return {};
        auto doc = SceneSerializer(*root.GetScene()).Snapshot();
        IDs ids;
        const uint64_t rootUUID = root.GetUUID();
        auto* original = Find(doc, rootUUID);
        if (!original) return {};
        if (original->contains("prefab"))
            for (auto& item : original->at("prefab").at("nodes"))
                ids[item.at("instance").get<uint64_t>()] = item.at("source");
        std::unordered_set<uint64_t> inside;
        const auto visit = [&](auto&& recurse, GameObject node) -> void {
            inside.insert(node.GetUUID());
            ids.try_emplace(node.GetUUID(), node.GetUUID());
            for (auto child : node.GetChildren()) recurse(recurse, child);
        };
        visit(visit, root);
        Json result = {{"scene", "Prefab"}, {"root", ids.at(rootUUID)}, {"objects", Json::array()}};
        std::unordered_set<uint64_t> deps;
        for (auto& obj : doc.at("objects"))
        {
            const uint64_t uuid = obj.at("uuid");
            if (!inside.contains(uuid)) continue;
            obj["uuid"] = ids.at(uuid);
            if (uuid == rootUUID)
            {
                obj["components"][Hierarchy]["parent"] = None;
                obj.erase("prefab");
            }
            else if (obj.contains("prefab")) Remap(obj["prefab"], ids);
            for (auto& component : obj.at("components"))
            {
                auto* cls = BClassRegistry::Get().Find(component.at("id").get<uint32_t>());
                if (!cls) continue;
                cls->ForEachProperty([&](const BProperty& prop) {
                    if (prop.typeId == BTypeId::AssetRef && component.contains(prop.name))
                        deps.insert(component.at(prop.name).get<uint64_t>());
                });
                if (component.contains("MaterialSlots"))
                    for (auto& slot : component.at("MaterialSlots")) deps.insert(slot.get<uint64_t>());
            }
            RemapProperties(obj["components"], ids, true);
            result["objects"].push_back(std::move(obj));
        }
        for (auto id : deps) if (id) result["dependencies"].push_back(id);
        return result.dump(2);
    }

    bool Prefab::Link(GameObject root, AssetHandle asset)
    {
        if (!root.IsValid() || root.GetScene()->IsRunning()) return false;
        const auto previous = Source(root);
        if (previous.IsValid() && previous != asset) return false;
        auto source = Template(asset);
        if (source.is_null()) return false;
        IDs instances;
        if (previous.IsValid())
        {
            auto old = Json::parse(root.GetComponent<SceneComponent>().PrefabLink);
            for (auto& item : old.at("nodes")) instances[item.at("source").get<uint64_t>()] = item.at("instance");
        }
        // A newly authored child uses its scene UUID as its first template key.
        for (auto& obj : source.at("objects"))
        {
            uint64_t key = obj.at("uuid");
            instances.try_emplace(key, key);
        }
        if (instances.at(source.at("root").get<uint64_t>()) != uint64_t(root.GetUUID())) return false;
        Json link = {{"asset", uint64_t(asset)}, {"nodes", Json::array()}};
        for (auto& obj : source.at("objects"))
        {
            const uint64_t id = obj.at("uuid");
            const auto instance = instances.at(id);
            if (!root.GetScene()->GetGameObject(UUID(instance)).IsValid()) return false;
            auto base = Properties(obj);
            RemapProperties(base, instances, true);
            link["nodes"].push_back({{"source", id}, {"instance", instance}, {"base", base},
                                     {"parent", obj.at("components").at(Hierarchy).at("parent")}});
        }
        root.GetComponent<SceneComponent>().PrefabLink = link.dump();
        return true;
    }

    void Prefab::UpdateDocument(Json& doc)
    {
        if (std::none_of(doc.at("objects").begin(), doc.at("objects").end(),
            [](const Json& o) { return o.contains("prefab"); })) return;
        auto original = doc;
        try
        {
            Allocator alloc(doc);
            std::unordered_map<uint64_t, Json> templates;
            std::unordered_set<uint64_t> checking;
            const auto resolve = [&](auto&& recurse, uint64_t asset) -> void {
                if (checking.contains(asset) || checking.size() >= 32)
                    throw std::runtime_error("Cyclic or excessively deep prefab nesting");
                if (templates.contains(asset)) return;
                checking.insert(asset);
                auto& source = templates[asset] = Template(asset);
                if (!source.is_null())
                    for (auto& obj : source.at("objects"))
                        if (obj.contains("prefab")) recurse(recurse, obj.at("prefab").at("asset").get<uint64_t>());
                checking.erase(asset);
            };
            std::unordered_set<uint64_t> processed;
            // Each nested link is expanded at most once. Refuse recursive sources.
            for (int pass = 0; pass <= 32; ++pass)
            {
                std::vector<uint64_t> roots;
                for (auto& obj : doc.at("objects"))
                    if (obj.contains("prefab") && processed.insert(obj.at("uuid").get<uint64_t>()).second)
                        roots.push_back(obj.at("uuid"));
                if (roots.empty()) break;
                if (pass == 32) throw std::runtime_error("Nested prefab depth exceeded");
                for (auto id : roots)
                {
                    auto* node = Find(doc, id);
                    if (!node || !node->contains("prefab")) continue;
                    const uint64_t asset = node->at("prefab").at("asset");
                    resolve(resolve, asset);
                    const auto& source = templates.at(asset);
                    if (source.is_null()) continue; // Retain the saved instance if its source is missing.
                    Expand(doc, id, source, asset, alloc, false, false);
                }
            }
            RepairHierarchy(doc);
            SceneSerializer::Validate(doc);
        }
        catch (const std::exception& e)
        {
            BOON_LOG_WARN("Could not update prefab hierarchy: {}", e.what());
            doc = std::move(original);
        }
    }

    GameObject Prefab::Instantiate(Scene& scene, AssetHandle asset, GameObject parent)
    {
        if (parent.IsValid() && parent.GetScene() != &scene) return {};
        auto source = Template(asset);
        if (source.is_null()) return {};
        const UUID root;
        Json added = {{"scene", "Prefab"}, {"objects", Json::array()}};
        auto occupied = SceneSerializer(scene).Snapshot();
        Allocator alloc(occupied);
        alloc.UUIDs.insert(root);
        Expand(added, root, source, asset, alloc, true, true);
        // Nested source edits may have added nodes after the outer prefab
        // was cooked. Reserve the destination entity slots for those too.
        UpdateDocument(added);
        Allocator finalIds(occupied);
        IDs slots;
        for (auto& obj : added.at("objects")) slots[obj.at("id").get<uint32_t>()] = finalIds.Entity();
        for (auto& obj : added.at("objects"))
        {
            obj["id"] = slots.at(obj.at("id").get<uint32_t>());
            auto& tree = obj.at("components").at(Hierarchy);
            if (tree.at("parent") != None) tree["parent"] = slots.at(tree.at("parent").get<uint32_t>());
            for (auto& child : tree.at("children")) child = slots.at(child.get<uint32_t>());
            if (obj.contains("prefab"))
                for (auto& item : obj.at("prefab").at("nodes"))
                    if (item.at("parent") != None && slots.contains(item.at("parent").get<uint32_t>()))
                        item["parent"] = slots.at(item.at("parent").get<uint32_t>());
        }
        if (!SceneSerializer(scene).Restore(std::move(added), false)) return {};
        auto obj = scene.GetGameObject(root);
        if (parent.IsValid()) obj.AttachTo(parent);
        return obj;
    }

    bool Prefab::Refresh(Scene& scene)
    {
        if (scene.IsRunning()) return false;
        SceneSerializer serializer(scene);
        auto doc = serializer.Snapshot();
        UpdateDocument(doc);
        return serializer.Restore(std::move(doc));
    }

    bool Prefab::Revert(GameObject root)
    {
        if (!root.IsValid() || root.GetScene()->IsRunning()) return false;
        auto asset = Source(root);
        auto source = Template(asset);
        if (source.is_null()) return false;
        SceneSerializer serializer(*root.GetScene());
        auto doc = serializer.Snapshot();
        Allocator alloc(doc);
        Expand(doc, root.GetUUID(), source, asset, alloc, true, false);
        RepairHierarchy(doc);
        UpdateDocument(doc);
        return serializer.Restore(std::move(doc));
    }

    void Prefab::Unpack(GameObject root)
    {
        if (root.IsValid()) root.GetComponent<SceneComponent>().PrefabLink.clear();
    }

    size_t Prefab::Overrides(GameObject root)
    {
        if (!Source(root).IsValid()) return 0;
        auto doc = SceneSerializer(*root.GetScene()).Snapshot();
        auto link = Json::parse(root.GetComponent<SceneComponent>().PrefabLink);
        size_t count = 0;
        for (auto& item : link.at("nodes"))
        {
            const uint64_t id = item.at("instance");
            auto* obj = Find(doc, id);
            if (!obj) { ++count; continue; }
            auto values = Properties(*obj);
            auto& base = item.at("base");
            if (id == uint64_t(root.GetUUID()))
            {
                values.erase("TransformComponent");
                base.erase("TransformComponent");
            }
            count += Json::diff(base, values).size();
        }
        return count;
    }
}
