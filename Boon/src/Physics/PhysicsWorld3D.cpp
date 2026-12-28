#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>

#include "Physics/PhysicsWorld3D.h"
#include "Physics/ColliderGeometry3D.h"
#include <cstdarg>
#include <cstdio>
#include "Scene/GameObject.h"
#include "Scene/Scene.h"
#include "Core/Time.h"
#include "Component/BoxCollider3DComponent.h"
#include "Component/SphereCollider3DComponent.h"
#include "Component/CapsuleCollider3DComponent.h"
#include "Component/CharacterController3D.h"
#include "Component/Rigidbody3D.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <unordered_map>

namespace Boon
{
namespace
{
    JPH::Vec3 ToJolt(glm::vec3 v) { return { v.x, v.y, v.z }; }
    JPH::Quat ToJolt(glm::quat q) { return { q.x, q.y, q.z, q.w }; }
    glm::vec3 FromJolt(JPH::Vec3 v) { return { v.GetX(), v.GetY(), v.GetZ() }; }
    glm::quat FromJolt(JPH::Quat q) { return { q.GetW(), q.GetX(), q.GetY(), q.GetZ() }; }

    void TraceJolt(const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        std::vfprintf(stderr, format, args);
        va_end(args);
        std::fputc('\n', stderr);
    }

    struct JoltRuntime
    {
        JoltRuntime()
        {
            JPH::RegisterDefaultAllocator();
            JPH::Trace = TraceJolt;
            JPH::Factory::sInstance = new JPH::Factory;
            JPH::RegisterTypes();
        }
        ~JoltRuntime()
        {
            JPH::UnregisterTypes();
            delete JPH::Factory::sInstance;
            JPH::Factory::sInstance = nullptr;
        }
    };

    // Four bits for the layer index, sixteen for the mask and two internal flags.
    using Layer = JPH::ObjectLayer;
    static_assert(sizeof(Layer) == 4);
    constexpr Layer Sensor = 1u << 20;
    constexpr Layer Moving = 1u << 21;
    Layer Pack(int index, int mask)
    {
        return std::clamp(index, 0, 15) | ((mask & 0xffffu) << 4);
    }
    bool Matches(Layer a, Layer b)
    {
        return ((a >> 4) & (1u << (b & 15))) && ((b >> 4) & (1u << (a & 15)));
    }

    struct Layers final : JPH::BroadPhaseLayerInterface, JPH::ObjectVsBroadPhaseLayerFilter,
                          JPH::ObjectLayerPairFilter
    {
        JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
        JPH::BroadPhaseLayer GetBroadPhaseLayer(Layer layer) const override
        {
            return JPH::BroadPhaseLayer((layer & Moving) ? 1 : 0);
        }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
        const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer l) const override
        {
            return l.GetValue() ? "Moving" : "Static";
        }
#endif
        bool ShouldCollide(Layer a, JPH::BroadPhaseLayer b) const override
        {
            return (a & Moving) || b.GetValue() != 0;
        }
        bool ShouldCollide(Layer a, Layer b) const override { return Matches(a, b); }
    };

    struct PairFilter final : JPH::ObjectLayerFilter
    {
        Layer source;
        explicit PairFilter(Layer layer) : source(layer) {}
        bool ShouldCollide(Layer target) const override
        {
            return Matches(source, target) && ((source & Sensor) || !(target & Sensor));
        }
    };

    struct Query final : JPH::ObjectLayerFilter, JPH::BodyFilter
    {
        Physics3D::QueryFilter filter;
        explicit Query(Physics3D::QueryFilter f) : filter(f) {}
        bool ShouldCollide(Layer layer) const override
        {
            return (filter.Mask & (1u << (layer & 15))) && (filter.IncludeTriggers || !(layer & Sensor));
        }
        bool ShouldCollideLocked(const JPH::Body& body) const override
        {
            return GameObjectID(body.GetUserData()) != filter.Ignore;
        }
    };

    using Kind = Physics3D::ColliderGeometry::Kind;
    struct Definition
    {
        Kind kind = Kind::Box;
        glm::vec3 size{}, offset{};
        Layer layer = 0;
        JPH::EMotionType motion = JPH::EMotionType::Static;
        float friction = .5f, bounce = 0, mass = 1, gravity = 1, damping = 0, angularDamping = 0, slope = 0;
        bool fixedRotation = false, continuous = false;
        bool operator==(const Definition&) const = default;

        JPH::ShapeRefC Shape() const
        {
            if (kind == Kind::Box) return new JPH::BoxShape(ToJolt(size), 0.f);
            if (kind == Kind::Sphere || size.y <= size.x) return new JPH::SphereShape(size.x);
            return new JPH::CapsuleShape(size.y - size.x, size.x);
        }
    };

    template<class T>
    void Surface(Definition& d, const T& collider, glm::vec3 scale)
    {
        d.layer = Pack(collider.Layer, collider.Mask) | (collider.IsTrigger ? Sensor : 0);
        d.offset = scale * collider.Offset;
        d.friction = std::max(0.f, collider.Friction);
        d.bounce = std::clamp(collider.Restitution, 0.f, 1.f);
    }

    bool Describe(SceneRegistry& registry, GameObjectID id, TransformComponent& transform, Definition& d)
    {
        if (auto* c = registry.try_get<CharacterController3D>(id); c && c->Enabled)
        {
            d.kind = Kind::Character;
            // World units keep the capsule independent of the character's visual mesh.
            d.size = { std::max(.01f, c->Radius), c->Height * .5f, 0 };
            d.slope = glm::radians(std::clamp(c->MaxSlope, 0.f, 89.f));
            d.layer = Pack(c->Layer, c->Mask) | Moving;
            return true;
        }

        auto scale = transform.GetWorldScale();
        const auto magnitude = glm::abs(scale);
        if (!(magnitude.x > 0 && magnitude.y > 0 && magnitude.z > 0)) return false;
        if (auto* box = registry.try_get<BoxCollider3DComponent>(id); box && box->Enabled)
        {
            Surface(d, *box, scale);
            d.size = glm::max(glm::abs(box->Size) * magnitude * .5f, glm::vec3(.001f));
        }
        else if (auto* sphere = registry.try_get<SphereCollider3DComponent>(id); sphere && sphere->Enabled)
        {
            Surface(d, *sphere, scale);
            d.kind = Kind::Sphere;
            d.size.x = std::max(.001f, sphere->Radius * std::max({ magnitude.x, magnitude.y, magnitude.z }));
        }
        else if (auto* capsule = registry.try_get<CapsuleCollider3DComponent>(id); capsule && capsule->Enabled)
        {
            Surface(d, *capsule, scale);
            d.kind = Kind::Capsule;
            d.size.x = std::max(.001f, capsule->Radius * std::max(magnitude.x, magnitude.z));
            d.size.y = capsule->Height * magnitude.y * .5f;
        }
        else return false;

        if (auto* rb = registry.try_get<Rigidbody3D>(id))
        {
            if (rb->Type == int(Rigidbody3D::BodyType::Dynamic)) d.motion = JPH::EMotionType::Dynamic;
            if (rb->Type == int(Rigidbody3D::BodyType::Kinematic)) d.motion = JPH::EMotionType::Kinematic;
            if (d.motion != JPH::EMotionType::Static) d.layer |= Moving;
            d.mass = std::max(.001f, rb->Mass);
            d.gravity = rb->GravityScale;
            d.damping = std::max(0.f, rb->LinearDamping);
            d.angularDamping = std::max(0.f, rb->AngularDamping);
            d.fixedRotation = rb->FixedRotation;
            d.continuous = rb->Continuous;
        }
        return true;
    }

    struct Entry
    {
        Definition def;
        JPH::BodyID body;
        JPH::Ref<JPH::CharacterVirtual> character;
        glm::vec3 position{};
        glm::quat rotation{1, 0, 0, 0};
        bool seen = false;
    };

    using Pair = std::pair<GameObjectID, GameObjectID>;
    using Pairs = std::set<Pair>;
    struct World
    {
        Layers layers;
        JPH::TempAllocatorMalloc allocator;
        JPH::JobSystemSingleThreaded jobs{ JPH::cMaxPhysicsJobs };
        JPH::PhysicsSystem system;
        std::unordered_map<GameObjectID, Entry> entries;
        Pairs overlaps;

        World() { system.Init(8192, 0, 16384, 8192, layers, layers, layers); }
        ~World()
        {
            for (auto& [id, entry] : entries) Destroy(entry);
        }

        void Destroy(Entry& e)
        {
            if (e.character) e.character = nullptr;
            else if (!e.body.IsInvalid())
            {
                system.GetBodyInterface().RemoveBody(e.body);
                system.GetBodyInterface().DestroyBody(e.body);
            }
            e.body = JPH::BodyID();
        }

        void Create(Entry& e, GameObjectID id, Rigidbody3D* rb)
        {
            auto& d = e.def;
            auto shape = d.Shape();
            if (d.kind == Kind::Character)
            {
                JPH::CharacterVirtualSettings settings;
                settings.mMaxSlopeAngle = d.slope;
                settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -d.size.x);
                settings.mShape = settings.mInnerBodyShape = shape;
                settings.mInnerBodyLayer = d.layer;
                e.character = new JPH::CharacterVirtual(&settings, ToJolt(e.position), JPH::Quat::sIdentity(),
                                                        uint32_t(id), &system);
                e.body = e.character->GetInnerBodyID();
                return;
            }

            JPH::BodyCreationSettings settings(shape, ToJolt(e.position + e.rotation * d.offset),
                                               ToJolt(e.rotation), d.motion, d.layer);
            settings.mUserData = uint32_t(id);
            settings.mIsSensor = (d.layer & Sensor) != 0;
            settings.mFriction = d.friction;
            settings.mRestitution = d.bounce;
            settings.mGravityFactor = d.gravity;
            settings.mLinearDamping = d.damping;
            settings.mAngularDamping = d.angularDamping;
            if (d.motion == JPH::EMotionType::Dynamic)
            {
                settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                settings.mMassPropertiesOverride.mMass = d.mass;
                settings.mLinearVelocity = ToJolt(rb->Velocity);
                if (d.continuous && !settings.mIsSensor) settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
                if (d.fixedRotation)
                    settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY |
                                            JPH::EAllowedDOFs::TranslationZ;
                else settings.mAngularVelocity = ToJolt(rb->AngularVelocity);
            }
            e.body = system.GetBodyInterface().CreateAndAddBody(settings,
                d.motion == JPH::EMotionType::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
        }

        void Sync(SceneRegistry& registry, float dt)
        {
            auto& bodies = system.GetBodyInterface();
            for (auto& [id, e] : entries) e.seen = false;
            auto visit = [&](GameObjectID id)
            {
                auto* t = registry.try_get<TransformComponent>(id);
                if (!t) return;
                auto it = entries.find(id);
                if (it != entries.end() && it->second.seen) return;
                Definition d;
                if (!Describe(registry, id, *t, d)) return;
                auto& e = entries[id];
                e.seen = true;
                const auto p = t->GetWorldPosition();
                const auto q = d.kind == Kind::Character ? glm::quat(1,0,0,0) : glm::normalize(t->GetWorldRotation());
                const bool changed = e.position != p || e.rotation != q;
                e.position = p;
                e.rotation = q;
                if (e.body.IsInvalid() || e.def != d)
                {
                    Destroy(e);
                    e.def = d;
                    Create(e, id, registry.try_get<Rigidbody3D>(id));
                    if (e.body.IsInvalid()) std::cerr << "Physics3D body capacity exceeded\n";
                }
                else if (e.character)
                {
                    if (changed) e.character->SetPosition(ToJolt(p));
                }
                else if (dt > 0 && d.motion == JPH::EMotionType::Kinematic)
                    bodies.MoveKinematic(e.body, ToJolt(p + q * d.offset), ToJolt(q), dt);
                else if (changed)
                    bodies.SetPositionAndRotation(e.body, ToJolt(p + q * d.offset), ToJolt(q),
                        d.motion == JPH::EMotionType::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
            };
            for (auto id : registry.view<CharacterController3D>())
            {
                auto& c = registry.get<CharacterController3D>(id);
                if (!c.Enabled)
                {
                    c.Velocity = c.DesiredVelocity = {};
                    c.Grounded = c.JumpRequested = false;
                }
                visit(id);
            }
            for (auto id : registry.view<BoxCollider3DComponent>()) visit(id);
            for (auto id : registry.view<SphereCollider3DComponent>()) visit(id);
            for (auto id : registry.view<CapsuleCollider3DComponent>()) visit(id);
            std::erase_if(entries, [&](auto& item)
            {
                if (item.second.seen && !item.second.body.IsInvalid()) return false;
                Destroy(item.second);
                return true;
            });
        }

        void Drive(Entry& e, Rigidbody3D& rb)
        {
            auto& bodies = system.GetBodyInterface();
            if (e.def.motion == JPH::EMotionType::Dynamic)
            {
                if (rb.HasPendingSetVelocity) bodies.SetLinearVelocity(e.body, ToJolt(rb.PendingSetVelocity));
                if (rb.HasPendingSetAngularVelocity && !e.def.fixedRotation)
                    bodies.SetAngularVelocity(e.body, ToJolt(rb.PendingSetAngularVelocity));
                if (rb.PendingForce != glm::vec3{}) bodies.AddForce(e.body, ToJolt(rb.PendingForce));
                if (rb.PendingImpulse != glm::vec3{}) bodies.AddImpulse(e.body, ToJolt(rb.PendingImpulse));
                if (!e.def.fixedRotation && rb.PendingTorque != glm::vec3{})
                    bodies.AddTorque(e.body, ToJolt(rb.PendingTorque));
            }
            rb.HasPendingSetVelocity = rb.HasPendingSetAngularVelocity = false;
            rb.PendingForce = rb.PendingImpulse = rb.PendingTorque = {};
        }

        void Walk(Entry& e, CharacterController3D& c, float dt)
        {
            auto& character = *e.character;
            auto gravity = system.GetGravity() * c.GravityScale;
            const bool supported = character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
            auto velocity = JPH::Vec3(c.DesiredVelocity.x, 0, c.DesiredVelocity.z);
            if (supported)
            {
                velocity += character.GetGroundVelocity();
                if (c.JumpRequested) velocity += JPH::Vec3::sAxisY() * c.JumpSpeed;
            }
            else velocity.SetY(character.GetLinearVelocity().GetY());
            character.SetLinearVelocity(velocity + gravity * dt);
            JPH::CharacterVirtual::ExtendedUpdateSettings step;
            step.mWalkStairsStepUp = JPH::Vec3::sAxisY() * std::max(0.f, c.StepHeight);
            step.mStickToFloorStepDown = c.JumpRequested ? JPH::Vec3::sZero() : -step.mWalkStairsStepUp;
            character.ExtendedUpdate(dt, gravity, step, {}, PairFilter(e.def.layer), {}, {}, allocator);
            c.Velocity = FromJolt(character.GetLinearVelocity());
            c.Grounded = character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
            c.DesiredVelocity = {};
            c.JumpRequested = false;
        }

        void ReadBack(Scene& scene, GameObjectID id, Entry& e)
        {
            auto& bodies = system.GetBodyInterface();
            GameObject object(id, &scene);
            if (e.character) e.position = FromJolt(e.character->GetPosition());
            else
            {
                auto* rb = scene.GetRegistry().try_get<Rigidbody3D>(id);
                if (!rb) return;
                rb->Awake = bodies.IsActive(e.body);
                rb->Velocity = FromJolt(bodies.GetLinearVelocity(e.body));
                rb->AngularVelocity = FromJolt(bodies.GetAngularVelocity(e.body));
                if (e.def.motion != JPH::EMotionType::Dynamic) return;
                e.rotation = FromJolt(bodies.GetRotation(e.body));
                e.position = FromJolt(bodies.GetPosition(e.body)) - e.rotation * e.def.offset;
            }

            auto position = e.position;
            auto rotation = e.rotation;
            auto parent = object.GetParent();
            if (parent.IsValid())
            {
                auto& t = parent.GetTransform();
                if (std::abs(glm::determinant(t.GetWorld())) < 1e-8f) return;
                position = glm::vec3(glm::inverse(t.GetWorld()) * glm::vec4(position, 1));
                rotation = glm::inverse(t.GetWorldRotation()) * rotation;
            }
            auto& t = object.GetTransform();
            if (t.GetLocalPosition() != position) t.SetLocalPosition(position);
            if (!e.character && t.GetLocalRotation() != rotation) t.SetLocalRotation(rotation);
            e.position = t.GetWorldPosition();
            if (!e.character) e.rotation = glm::normalize(t.GetWorldRotation());
        }

        Pairs CollectOverlaps()
        {
            Pairs result;
            auto& bodies = system.GetBodyInterface();
            for (auto& [id, e] : entries)
            {
                if (!(e.def.layer & Sensor)) continue;
                JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
                system.GetNarrowPhaseQuery().CollideShape(bodies.GetShape(e.body), JPH::Vec3::sReplicate(1),
                    bodies.GetCenterOfMassTransform(e.body), {}, JPH::RVec3::sZero(), hits,
                    {}, PairFilter(e.def.layer), JPH::IgnoreSingleBodyFilter(e.body));
                for (auto& hit : hits.mHits)
                {
                    auto other = GameObjectID(bodies.GetUserData(hit.mBodyID2));
                    result.emplace(std::min(id, other), std::max(id, other));
                }
            }
            return result;
        }
    };
}

bool Physics3D::GetColliderGeometry(GameObject object, ColliderGeometry& out)
{
    if (!object.IsValid() || !object.HasComponent<TransformComponent>()) return false;
    auto& t = object.GetTransform();
    Definition d;
    if (!Describe(object.GetScene()->GetRegistry(), object, t, d)) return false;
    out.Shape = d.kind;
    out.Rotation = d.kind == Kind::Character ? glm::quat(1,0,0,0) : glm::normalize(t.GetWorldRotation());
    out.Center = t.GetWorldPosition() + out.Rotation * d.offset;
    out.HalfExtents = d.size;
    out.Radius = d.size.x;
    out.HalfCylinder = std::max(0.f, d.size.y - d.size.x);
    out.IsTrigger = (d.layer & Sensor) != 0;
    return true;
}

struct PhysicsWorld3D::Impl
{
    explicit Impl(Scene& scene) : owner(scene) {}
    Scene& owner;
    std::unique_ptr<World> world;

    World* Sync(Scene& scene, float dt = 0)
    {
        auto& r = scene.GetRegistry();
        if (!world)
        {
            if (r.view<BoxCollider3DComponent>().empty() && r.view<SphereCollider3DComponent>().empty() &&
                r.view<CapsuleCollider3DComponent>().empty() && r.view<CharacterController3D>().empty()) return nullptr;
            static JoltRuntime runtime;
            world = std::make_unique<World>();
        }
        world->Sync(r, dt);
        return world.get();
    }

    virtual ~Impl() = default;
    virtual Physics3D::Hit Raycast(Scene& scene, glm::vec3 origin, glm::vec3 direction,
                                    float distance, Physics3D::QueryFilter filter)
    {
        Physics3D::Hit result{ NullGameObject, distance };
        float length = glm::length(direction);
        if (!(length > 0) || !std::isfinite(length) || !(distance > 0) || !std::isfinite(distance)) return result;
        if (!Sync(scene)) return result;
        Query query(filter);
        JPH::RRayCast ray(ToJolt(origin), ToJolt(direction / length * distance));
        JPH::RayCastResult hit;
        if (world->system.GetNarrowPhaseQuery().CastRay(ray, hit, {}, query, query))
        {
            JPH::BodyLockRead lock(world->system.GetBodyLockInterface(), hit.mBodyID);
            if (!lock.Succeeded()) return result;
            const auto& body = lock.GetBody();
            auto point = ray.GetPointOnRay(hit.mFraction);
            result.Entity = GameObjectID(body.GetUserData());
            result.Distance = hit.mFraction * distance;
            result.Position = FromJolt(point);
            result.Normal = FromJolt(body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, point));
        }
        return result;
    }

    virtual glm::vec3 Move(Scene& scene, glm::vec3 center, glm::vec3 half, glm::vec3 delta,
                           Physics3D::QueryFilter filter)
    {
        if (!Sync(scene)) return center + delta;
        Query query(filter);
        JPH::BoxShape box(ToJolt(glm::max(glm::abs(half), glm::vec3(.001f))), 0.f);
        box.SetEmbedded();
        for (int axis = 0; axis < 3; ++axis)
        {
            if (delta[axis] == 0) continue;
            glm::vec3 step{};
            step[axis] = delta[axis];
            auto cast = JPH::RShapeCast::sFromWorldTransform(&box, JPH::Vec3::sReplicate(1),
                JPH::RMat44::sTranslation(ToJolt(center)), ToJolt(step));
            JPH::AllHitCollisionCollector<JPH::CastShapeCollector> hits;
            world->system.GetNarrowPhaseQuery().CastShape(cast, {}, JPH::RVec3::sZero(), hits, {}, query, query);
            float fraction = 1.f;
            for (auto& hit : hits.mHits)
                if (hit.mPenetrationAxis.Dot(ToJolt(step)) > 0)
                    fraction = std::min(fraction, hit.mFraction);
            center += step * fraction;
        }
        return center;
    }

    static void Notify(Scene& scene, Pair pair, bool begin)
    {
        GameObject a(pair.first, &scene), b(pair.second, &scene);
        if (!a.IsValid() || !b.IsValid()) return;
        if (begin)
        {
            scene.OnBeginOverlap(a, b);
            scene.OnBeginOverlap(b, a);
        }
        else
        {
            scene.OnEndOverlap(a, b);
            scene.OnEndOverlap(b, a);
        }
    }
};

PhysicsWorld3D::PhysicsWorld3D(Scene& owner) : m_Impl(std::make_unique<Impl>(owner)) {}
PhysicsWorld3D::~PhysicsWorld3D() = default;

void PhysicsWorld3D::Begin() { m_Impl->Sync(m_Impl->owner); }

void PhysicsWorld3D::End()
{
    auto* scene = &m_Impl->owner;
    m_Impl->world.reset();
    auto& r = scene->GetRegistry();
    for (auto id : r.view<CharacterController3D>())
    {
        auto& c = r.get<CharacterController3D>(id);
        c.DesiredVelocity = c.Velocity = {};
        c.Grounded = c.JumpRequested = false;
    }
    for (auto id : r.view<Rigidbody3D>())
    {
        auto& rb = r.get<Rigidbody3D>(id);
        rb.Velocity = rb.AngularVelocity = rb.PendingForce = rb.PendingImpulse = rb.PendingTorque = {};
        rb.HasPendingSetVelocity = rb.HasPendingSetAngularVelocity = false;
        rb.Awake = false;
    }
}

void PhysicsWorld3D::Remove(GameObjectID id)
{
    auto* scene = &m_Impl->owner;
    auto* world = m_Impl->world.get();
    if (!world) return;
    if (auto i = world->entries.find(id); i != world->entries.end())
    {
        world->Destroy(i->second);
        world->entries.erase(i);
    }
    Pairs ended;
    std::erase_if(world->overlaps, [&](Pair pair)
    {
        if (pair.first != id && pair.second != id) return false;
        ended.insert(pair);
        return true;
    });
    for (auto pair : ended) Impl::Notify(*scene, pair, false);
}

void PhysicsWorld3D::Step()
{
    auto* scene = &m_Impl->owner;
    if (!scene->IsRunning()) return;
    float dt = scene->GetTime().GetFixedTimeStep();
    if (!(dt > 0)) return;
    auto* world = m_Impl->Sync(*scene, dt);
    if (!world) return;
    auto& registry = scene->GetRegistry();
    for (auto& [id, e] : world->entries)
    {
        if (e.character) world->Walk(e, registry.get<CharacterController3D>(id), dt);
        else if (auto* rb = registry.try_get<Rigidbody3D>(id)) world->Drive(e, *rb);
    }
    if (!world->entries.empty() && world->system.Update(dt, 1, &world->allocator, &world->jobs)
        != JPH::EPhysicsUpdateError::None)
        std::cerr << "Physics3D exceeded Jolt contact or pair capacity\n";
    for (auto& [id, e] : world->entries) world->ReadBack(*scene, id, e);

    auto previous = std::move(world->overlaps);
    world->overlaps = world->CollectOverlaps();
    // A project callback can end play or issue another query. Finish reading
    // world state before handing control to script code.
    Pairs ended, began;
    for (auto pair : previous)
        if (!world->overlaps.contains(pair)) ended.insert(pair);
    for (auto pair : world->overlaps)
        if (!previous.contains(pair)) began.insert(pair);
    for (auto pair : ended)
        if (scene->IsRunning()) Impl::Notify(*scene, pair, false);
    for (auto pair : began)
        if (scene->IsRunning()) Impl::Notify(*scene, pair, true);
}

Physics3D::Hit PhysicsWorld3D::Raycast(glm::vec3 o, glm::vec3 d, float length, Physics3D::QueryFilter filter)
{
    return m_Impl->Raycast(m_Impl->owner, o, d, length, filter);
}

glm::vec3 PhysicsWorld3D::Move(glm::vec3 p, glm::vec3 half, glm::vec3 delta, Physics3D::QueryFilter filter)
{
    return m_Impl->Move(m_Impl->owner, p, half, delta, filter);
}
}
