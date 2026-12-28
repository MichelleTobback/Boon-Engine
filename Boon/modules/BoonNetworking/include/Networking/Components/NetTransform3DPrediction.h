#pragma once

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>


namespace Boon
{
    // Transport-agnostic pose buffering. Feed snapshots in server tick order and
    // sample at (latestServerTime - interpolationDelay). Teleports bypass blending.
    struct NetTransform3DSnapshot
    {
        uint32_t Tick = 0;
        double Time = 0.0;
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 Scale{1.0f};
        bool Teleport = false;
    };

    class NetTransform3DInterpolator
    {
    public:
        explicit NetTransform3DInterpolator(float delaySeconds = .1f) : m_Delay(delaySeconds) {}
        void SetInterpolationDelay(float seconds) { m_Delay = glm::max(0.f, seconds); }
        void Reset() { m_Count = m_Head = 0; }
        void Push(const NetTransform3DSnapshot& sample)
        {
            if (m_Count && sample.Time <= At(m_Count - 1).Time) return;
            if (sample.Teleport) Reset();
            m_Samples[m_Head] = sample;
            m_Head = (m_Head + 1) % Capacity;
            if (m_Count < Capacity) ++m_Count;
        }

        bool Sample(double renderTime, NetTransform3DSnapshot& out) const
        {
            if (!m_Count) return false;
            const double target = renderTime - m_Delay;
            out = At(0);
            if (target <= out.Time) return true;
            for (size_t i = 1; i < m_Count; ++i)
            {
                const auto& next = At(i);
                if (target < next.Time)
                {
                    const float t = float((target - out.Time) / (next.Time - out.Time));
                    out.Position = glm::mix(out.Position, next.Position, t);
                    out.Scale = glm::mix(out.Scale, next.Scale, t);
                    out.Rotation = glm::slerp(out.Rotation, next.Rotation, t);
                    return true;
                }
                out = next;
            }
            return true; // hold when the buffer runs dry
        }

    private:
        static constexpr size_t Capacity = 16;
        const NetTransform3DSnapshot& At(size_t i) const
        {
            return m_Samples[(m_Head + Capacity - m_Count + i) % Capacity];
        }
        std::array<NetTransform3DSnapshot, Capacity> m_Samples{};
        size_t m_Head = 0, m_Count = 0;
        float m_Delay;
    };

    // An acknowledgement describes the state AFTER processing that command.
    // The callback replays only the owned character, never the entire scene.
    template<class State, class Input, size_t Capacity = 128>
    class NetTransform3DPrediction
    {
        static_assert(Capacity > 0);
    public:
        void Reset(uint32_t tick, const State& state)
        {
            m_Tick = m_Ack = tick;
            m_State = state;
            m_Head = m_Count = 0;
        }
        const State& StateValue() const { return m_State; }
        uint32_t Tick() const { return m_Tick; }

        template<class Fn> void Step(const Input& input, float dt, Fn&& simulate)
        {
            m_History[m_Head] = input;
            m_Head = (m_Head + 1) % Capacity;
            if (m_Count < Capacity) ++m_Count;
            ++m_Tick;
            simulate(m_State, input, dt);
        }

        template<class Fn> bool Reconcile(uint32_t ack, const State& authoritative, float dt, Fn&& simulate)
        {
            const auto pending = uint32_t(m_Tick - ack);
            if (int32_t(ack - m_Ack) <= 0 || pending > m_Count) return false;
            m_State = authoritative;
            m_Ack = ack;
            m_Count = pending;
            for (size_t i = 0; i < pending; ++i)
                simulate(m_State, m_History[(m_Head + Capacity - pending + i) % Capacity], dt);
            return true;
        }

    private:
        std::array<Input, Capacity> m_History{};
        State m_State{};
        uint32_t m_Tick = 0, m_Ack = 0;
        size_t m_Head = 0, m_Count = 0;
    };
}
