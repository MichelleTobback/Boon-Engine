#include "Scene/SceneSerializer.h"
#include "Scene/Prefab.h"
#include "Component/NameComponent.h"
#include "Component/MeshRendererComponent.h"
#include "Component/SceneComponent.h"
#include "Asset/Asset.h"
#include "Asset/AssetRef.h"
#include "BoonDebug/Logger.h"

#include "Scene/GameObject.h"
#include "Reflection/BClass.h"
#include "Core/FileSystem.h"

#include <iostream>
#include <unordered_set>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

using namespace Boon;

Boon::SceneSerializer::SceneSerializer(Scene& scene)
	: m_Context(scene){}

void Boon::SceneSerializer::Serialize(const std::filesystem::path& dst)
{
    FileSystem::WriteText(FileSystem::Normalize(dst), Snapshot().dump(4));
}

json SceneSerializer::Snapshot()
{
    json j;
    j["scene"] = m_Context.m_Name;

    j["objects"] = json::array();   // array to hold all game objects

    m_Context.ForeachGameObject([&](GameObject gameObject)
        {
            json jObj;
            jObj["uuid"] = static_cast<uint64_t>(gameObject.GetUUID());
            jObj["id"] = static_cast<uint64_t>((GameObjectID)gameObject);
            jObj["components"] = json::object();
            const auto& node = gameObject.GetComponent<SceneComponent>();
            if (node.EditorFlags) jObj["editor"] = node.EditorFlags;
            if (!node.PrefabLink.empty()) jObj["prefab"] = json::parse(node.PrefabLink);

            json& scene = jObj["components"]["scene component"];
            scene["id"] = 0;
            scene["parent"] = static_cast<uint32_t>((GameObjectID)gameObject.GetParent());
            scene["children"] = json::array();
            for (auto child : gameObject.GetChildren())
            {
                scene["children"].push_back((uint32_t)(GameObjectID)child);
            }

            // Iterate over all registered component classes
            BClassRegistry::Get().ForEach([&](const BClass& cls)
                {
                    if (!gameObject.HasComponentByClass(&cls))
                        return;

                    json jComponent = json::object();
                    jComponent["id"] = cls.hash;
                    uint8_t* base = reinterpret_cast<uint8_t*>(gameObject.GetComponentByClass(&cls));
                    // Iterate over component properties
                    cls.ForEachProperty([&](const BProperty& prop)
                        {
                            json jValue;

                            // ---- VALUE EXTRACTION ----
                            switch (prop.typeId)
                            {
                            case BTypeId::Int:
                                jValue = *reinterpret_cast<int32_t*>(base + prop.offset);
                                break;

                            case BTypeId::Uint:
                                jValue = *reinterpret_cast<uint32_t*>(base + prop.offset);
                                break;

                            case BTypeId::Int64:
                                jValue = *reinterpret_cast<int64_t*>(base + prop.offset);
                                break;

                            case BTypeId::Uint64:
                                jValue = *reinterpret_cast<uint64_t*>(base + prop.offset);
                                break;

                            case BTypeId::Float:
                                jValue = *reinterpret_cast<float*>(base + prop.offset);
                                break;

                            case BTypeId::Bool:
                                jValue = *reinterpret_cast<bool*>(base + prop.offset);
                                break;

                            case BTypeId::String:
                                jValue = *reinterpret_cast<std::string*>(base + prop.offset);
                                break;

                            case BTypeId::Float2:
                            {
                                auto v = *reinterpret_cast<glm::vec2*>(base + prop.offset);
                                jValue = { v.x, v.y };
                                break;
                            }
                            case BTypeId::Float3:
                            {
                                auto v = *reinterpret_cast<glm::vec3*>(base + prop.offset);
                                jValue = { v.x, v.y, v.z };
                                break;
                            }
                            case BTypeId::Float4:
                            {
                                auto v = *reinterpret_cast<glm::vec4*>(base + prop.offset);
                                jValue = { v.x, v.y, v.z, v.w };
                                break;
                            }
                            case BTypeId::Int2:
                            {
                                auto v = *reinterpret_cast<glm::ivec2*>(base + prop.offset);
                                jValue = { v.x, v.y };
                                break;
                            }
                            case BTypeId::Int3:
                            {
                                auto v = *reinterpret_cast<glm::ivec3*>(base + prop.offset);
                                jValue = { v.x, v.y, v.z };
                                break;
                            }
                            case BTypeId::Int4:
                            {
                                auto v = *reinterpret_cast<glm::ivec4*>(base + prop.offset);
                                jValue = { v.x, v.y, v.z, v.w };
                                break;
                            }
                            case BTypeId::AssetRef:
                            {
                                AssetHandle* pAsset = reinterpret_cast<AssetHandle*>(base + prop.offset);
                                jValue = static_cast<uint64_t>(*pAsset);
                                break;
                            }
                            case BTypeId::BRef:
                            {
                                const auto& ref = *reinterpret_cast<BRefBase*>(base + prop.offset);
                                jValue["uuid"] = ref.Owner().IsValid() ? static_cast<uint64_t>(ref.Owner().GetUUID()) : 0;
                                jValue["object"] = (GameObjectID)ref.Owner();
                                break;
                            }

                            case BTypeId::UserDefined:
                            {
                                size_t size = prop.size;
                                const uint8_t* ptr = base + prop.offset;

                                json byteArray = json::array();
                                for (size_t i = 0; i < size; i++)
                                    byteArray.push_back(ptr[i]);

                                jValue = byteArray;
                                break;
                            }
                            default:
                                jValue = nullptr;
                                break;
                            }

                            jComponent[prop.name] = jValue;
                        });

                    if (cls.type == typeid(MeshRendererComponent))
                    {
                        for (auto handle : gameObject.GetComponent<MeshRendererComponent>().MaterialSlots)
                            jComponent["MaterialSlots"].push_back(static_cast<uint64_t>(handle));
                    }
                    jObj["components"][cls.name] = jComponent;
                });

            j["objects"].push_back(jObj);
        });
        
        return j;
}


void Boon::SceneSerializer::Deserialize(const std::filesystem::path& src)
{
    const std::filesystem::path normalizedPath = FileSystem::Normalize(src);

    const std::string text = FileSystem::ReadText(normalizedPath);

    if (text.empty())
    {
        BOON_LOG_ERROR("Could not open scene file: {}", normalizedPath.string());
        return;
    }

    json j;

    try
    {
        j = json::parse(text);
    }
    catch (const std::exception& e)
    {
        BOON_LOG_ERROR("Failed to parse scene file '{}': {}", normalizedPath.string(), e.what());

        return;
    }

    try
    {
        Validate(j);
        Prefab::UpdateDocument(j);
        Load(j, normalizedPath, false);
    }
    catch (const std::exception& e)
    {
        BOON_LOG_ERROR("Invalid scene in {}: {}", normalizedPath.string(), e.what());
    }
}

namespace
{
    using Parents = std::unordered_map<GameObjectID, GameObjectID>;

    Parents ValidateHierarchy(const json& j)
    {
        Parents parents;
        if (!j.at("objects").is_array() || !j.at("scene").is_string())
            throw std::runtime_error("Expected a scene name and object array");
        std::unordered_set<uint64_t> uuids;
        for (const auto& entry : j.at("objects"))
        {
            const auto uuid = entry.at("uuid").get<uint64_t>();
            const auto id = entry.at("id").get<GameObjectID>();
            if (!uuid || !uuids.insert(uuid).second || id == NullGameObject || parents.contains(id))
                throw std::runtime_error("Invalid or duplicate UUID or entity ID");
            const auto& components = entry.at("components");
            parents[id] = components.contains("scene component")
                ? components.at("scene component").at("parent").get<GameObjectID>() : GameObjectID(NullGameObject);
        }
        std::unordered_set<GameObjectID> checked;
        for (auto [id, parent] : parents)
        {
            std::unordered_set<GameObjectID> path;
            for (auto node = id; node != NullGameObject && !checked.contains(node); node = parents.at(node))
            {
                if (!parents.contains(node)) throw std::runtime_error("Missing scene parent");
                if (!path.insert(node).second) throw std::runtime_error("Hierarchy cycle");
            }
            checked.insert(path.begin(), path.end());
        }
        return parents;
    }
}

void SceneSerializer::Validate(const json& document)
{
    ValidateHierarchy(document);
}

bool SceneSerializer::Restore(json document, bool replace)
{
    if (m_Context.IsRunning() && replace) return false;
    return Load(document, "memory", replace);
}

bool SceneSerializer::Load(json& j, const std::filesystem::path& normalizedPath, bool replace)
{
    auto parents = ValidateHierarchy(j);
    if (replace) Clear();
    // Load scene name
    if (replace || m_Context.m_EntityMap.empty()) m_Context.m_Name = j["scene"].get<std::string>();

    struct PendingRef { GameObject owner; const BClass* cls; size_t offset; uint64_t uuid; GameObjectID legacy; bool hasUuid; };
    std::vector<PendingRef> pendingRefs;

    // Load objects
    for (auto& jObj : j["objects"])
    {
        uint64_t uuid = jObj["uuid"].get<uint64_t>();
        GameObjectID id = jObj["id"].get<GameObjectID>();

        // 1. Create or fetch game object
        GameObject gameObject = m_Context.Instantiate(uuid, id);
        auto& node = gameObject.GetComponent<SceneComponent>();
        node.EditorFlags = jObj.value("editor", uint8_t(0));
        if (jObj.contains("prefab")) node.PrefabLink = jObj.at("prefab").dump();

        // 2. Deserialize manual components
        if (jObj["components"].contains("scene component"))
        {
            const json& sceneCmp = jObj["components"]["scene component"];
        
            SceneComponent& scene = gameObject.GetOrAddComponent<SceneComponent>();
        
            scene.m_Parent = (GameObjectID)sceneCmp["parent"].get<uint64_t>();
            if (sceneCmp.contains("children"))
                for (auto& child : sceneCmp["children"])
                {
                    const auto childId = child.get<GameObjectID>();
                    if (parents.contains(childId) && parents.at(childId) == id)
                        scene.AddChild(GameObject(childId, &m_Context));
                }
        }

        // 3. Deserialize reflected components
        for (auto& [clsName, jComponent] : jObj["components"].items())
        {

            // Look up reflected component class
            const BClass* cls = BClassRegistry::Get().Find(jComponent["id"].get<uint32_t>());
            if (!cls)
            {
                //BOON_WARN("Unknown component class '{}' while deserializing.", clsName);
                continue;
            }

            // Ensure the GameObject has the component
            void* component = gameObject.GetOrAddComponentByClass(cls);
            if (component && jComponent.contains("MaterialSlots") &&
                cls->type == typeid(MeshRendererComponent))
            {
                const auto& slots = jComponent.at("MaterialSlots");
                if (slots.is_array() && slots.size() <= 4096)
                    for (const auto& handle : slots)
                        gameObject.GetComponent<MeshRendererComponent>().MaterialSlots.emplace_back(
                            handle.is_number_unsigned() ? handle.get<uint64_t>() : 0);
            }

            uint8_t* base = reinterpret_cast<uint8_t*>(component);

            // 4. Deserialize properties
            cls->ForEachProperty([&](const BProperty& prop)
                {
                    if (!jComponent.contains(prop.name))
                        return;

                    const json& jValue = jComponent[prop.name];

                    switch (prop.typeId)
                    {
                    case BTypeId::Int:
                        *reinterpret_cast<int32_t*>(base + prop.offset) = jValue.get<int32_t>();
                        break;

                    case BTypeId::Uint:
                        *reinterpret_cast<uint32_t*>(base + prop.offset) = jValue.get<uint32_t>();
                        break;

                    case BTypeId::Int64:
                        *reinterpret_cast<int64_t*>(base + prop.offset) = jValue.get<int64_t>();
                        break;

                    case BTypeId::Uint64:
                        *reinterpret_cast<uint64_t*>(base + prop.offset) = jValue.get<uint64_t>();
                        break;

                    case BTypeId::Float:
                        *reinterpret_cast<float*>(base + prop.offset) = jValue.get<float>();
                        break;

                    case BTypeId::Bool:
                        *reinterpret_cast<bool*>(base + prop.offset) = jValue.get<bool>();
                        break;

                    case BTypeId::String:
                        *reinterpret_cast<std::string*>(base + prop.offset) = jValue.get<std::string>();
                        break;

                    case BTypeId::Float2:
                    {
                        glm::vec2 v;
                        v.x = jValue[0].get<float>();
                        v.y = jValue[1].get<float>();
                        *reinterpret_cast<glm::vec2*>(base + prop.offset) = v;
                        break;
                    }

                    case BTypeId::Float3:
                    {
                        glm::vec3 v;
                        v.x = jValue[0].get<float>();
                        v.y = jValue[1].get<float>();
                        v.z = jValue[2].get<float>();
                        *reinterpret_cast<glm::vec3*>(base + prop.offset) = v;
                        break;
                    }

                    case BTypeId::Float4:
                    {
                        glm::vec4 v;
                        v.x = jValue[0].get<float>();
                        v.y = jValue[1].get<float>();
                        v.z = jValue[2].get<float>();
                        v.w = jValue[3].get<float>();
                        *reinterpret_cast<glm::vec4*>(base + prop.offset) = v;
                        break;
                    }

                    case BTypeId::Int2:
                    {
                        glm::ivec2 v;
                        v.x = jValue[0].get<int>();
                        v.y = jValue[1].get<int>();
                        *reinterpret_cast<glm::ivec2*>(base + prop.offset) = v;
                        break;
                    }

                    case BTypeId::Int3:
                    {
                        glm::ivec3 v;
                        v.x = jValue[0].get<int>();
                        v.y = jValue[1].get<int>();
                        v.z = jValue[2].get<int>();
                        *reinterpret_cast<glm::ivec3*>(base + prop.offset) = v;
                        break;
                    }

                    case BTypeId::Int4:
                    {
                        glm::ivec4 v;
                        v.x = jValue[0].get<int>();
                        v.y = jValue[1].get<int>();
                        v.z = jValue[2].get<int>();
                        v.w = jValue[3].get<int>();
                        *reinterpret_cast<glm::ivec4*>(base + prop.offset) = v;
                        break;
                    }

                    case BTypeId::AssetRef:
                    {
                        *reinterpret_cast<AssetHandle*>(base + prop.offset) = jValue.get<uint64_t>();
                        break;
                    }

                    case BTypeId::BRef:
                    {
                        auto& ref = *reinterpret_cast<BRefBase*>(base + prop.offset);
                        ref.Set(GameObject());
                        PendingRef pending{ gameObject, cls, prop.offset, 0, NullGameObject, jValue.contains("uuid") };
                        if (pending.hasUuid) pending.uuid = jValue["uuid"].get<uint64_t>();
                        else if (jValue.contains("object")) pending.legacy = jValue["object"].get<GameObjectID>();
                        pendingRefs.push_back(pending);
                        break;
                    }

                    case BTypeId::UserDefined:
                    {
                        size_t size = prop.size;
                        uint8_t* ptr = base + prop.offset;

                        const json& byteArray = jValue;

                        for (size_t i = 0; i < size; i++)
                            ptr[i] = byteArray[i].get<uint8_t>();

                        break;
                    }

                    default:
                        break;
                    }
                });
        }
        // Reflection restores Euler angles directly. Rebuild the quaternion
        // without walking a partially loaded hierarchy.
        auto& transform = gameObject.GetTransform();
        transform.m_LocalRotQ = glm::quat(glm::radians(transform.m_LocalEuler));
        transform.m_DirtyFlags = TransformComponent::TransformFlag::All;
    }
    for (auto [id, parent] : parents)
        if (parent != NullGameObject)
            GameObject(parent, &m_Context).GetComponent<SceneComponent>().AddChild(GameObject(id, &m_Context));

    for (auto& pending : pendingRefs)
    {
        auto* component = static_cast<uint8_t*>(pending.owner.GetComponentByClass(pending.cls));
        if (!component) continue;
        auto* refPtr = reinterpret_cast<BRefBase*>(component + pending.offset);
        GameObject target = pending.hasUuid ? (pending.uuid ? m_Context.GetGameObject(UUID(pending.uuid)) : GameObject()) : GameObject(pending.legacy, &m_Context);
        if (target.IsValid() && (!refPtr->Class() || target.HasComponentByClass(refPtr->Class()))) refPtr->Set(target);
        else if (pending.hasUuid ? pending.uuid != 0 : pending.legacy != NullGameObject)
            BOON_LOG_WARN("Could not resolve {} reference on object {} in {}", pending.cls->name,
                static_cast<uint64_t>(pending.owner.GetUUID()), normalizedPath.string());
    }
    return true;
}


void Boon::SceneSerializer::Clear()
{
	m_Context.m_Commands = {};
    m_Context.m_ObjectsPendingDestroy = {};
    m_Context.GetRegistry().clear();
    m_Context.m_EntityMap.clear();
}

void Boon::SceneSerializer::Copy(Scene& from)
{
    if (&from == &m_Context) return;
    std::vector<GameObject> objects, copies;
    from.ForeachGameObject([&](GameObject source) { objects.push_back(source); });
    CopyObjects(objects, true, copies);
}

std::vector<GameObject> SceneSerializer::Duplicate(const std::vector<GameObject>& selection)
{
    std::vector<GameObject> objects, copies;
    std::unordered_set<GameObjectID> seen;
    const auto visit = [&](auto&& recurse, GameObject object) -> void {
        if (object.GetScene() != &m_Context || !object.IsValid() || !seen.insert(object).second) return;
        objects.push_back(object);
        for (auto child : object.GetChildren()) recurse(recurse, child);
    };
    for (auto root : selection) visit(visit, root);
    CopyObjects(objects, false, copies);
    return copies;
}

void SceneSerializer::CopyObjects(const std::vector<GameObject>& objects, bool preserveIds,
                                  std::vector<GameObject>& copies)
{
    // Allocate before binding, so both forward and backward references resolve.
    std::unordered_map<GameObjectID, GameObject> remap;
    for (auto src : objects)
    {
        auto dst = preserveIds ? m_Context.Instantiate(src.GetUUID(), GameObjectID(src)) : m_Context.Instantiate();
        copies.push_back(dst);
        remap.emplace(GameObjectID(src), dst);
    }
    std::unordered_map<uint64_t, uint64_t> uuids;
    for (auto src : objects) uuids[src.GetUUID()] = remap.at(GameObjectID(src)).GetUUID();
    const auto mapped = [&](GameObject source) {
        if (!source.IsValid()) return GameObject();
        auto it = remap.find(GameObjectID(source));
        if (it != remap.end()) return it->second;
        return source.GetScene() == &m_Context ? source : GameObject();
    };
    for (auto src : objects)
    {
        auto dst = mapped(src);
        const auto& from = src.GetComponent<SceneComponent>();
        auto& to = dst.GetComponent<SceneComponent>();
        to.EditorFlags = from.EditorFlags;
        if (!from.PrefabLink.empty())
            to.PrefabLink = preserveIds ? from.PrefabLink : Prefab::RemapLink(from.PrefabLink, uuids);
        BClassRegistry::Get().ForEach([&](BClass& cls)
        {
            if (!src.HasComponentByClass(&cls)) return;
            auto* component = static_cast<uint8_t*>(dst.GetOrAddComponentByClass(&cls));
            cls.copyInstance(src.GetComponentByClass(&cls), component);
            cls.ForEachProperty([&](const BProperty& prop)
            {
                if (prop.typeId != BTypeId::BRef) return;
                auto& ref = *reinterpret_cast<BRefBase*>(component + prop.offset);
                ref.Set(mapped(ref.Owner()));
            });
        });
        dst.GetComponent<NameComponent>().Name = src.GetComponent<NameComponent>().Name;
        auto& transform = dst.GetTransform();
        transform.m_Owner = &dst.GetComponent<SceneComponent>();
        transform.m_DirtyFlags = TransformComponent::TransformFlag::All;
    }
    // SceneComponent is not reflected. Restore ordered child links explicitly.
    for (auto src : objects)
    {
        auto dst = mapped(src);
        for (auto child : src.GetChildren())
            if (child.IsValid() && remap.contains(GameObjectID(child))) mapped(child).AttachTo(dst);
        auto parent = src.GetParent();
        if (parent.IsValid() && !remap.contains(GameObjectID(parent)) && !preserveIds) dst.AttachTo(parent);
    }
}
