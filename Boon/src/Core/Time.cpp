#include "Core/Time.h"

#if !defined(__EMSCRIPTEN__)
#include <thread>
#endif

namespace Boon
{
    void Time::Start()
    {
        m_StartTime = Now();
        m_LastTime = m_StartTime;
        m_CurrentTime = m_StartTime;

        m_DeltaTime = 0.0f;
        m_Accumulator = 0.0f;
        m_InterpolationAlpha = 0.0f;
    }

    void Time::Step()
    {
        m_CurrentTime = Now();

        m_DeltaTime = std::chrono::duration<float>(m_CurrentTime - m_LastTime).count();
        m_LastTime = m_CurrentTime;

        constexpr float maxAccumulatedTime = 0.5f;

        m_Accumulator += m_DeltaTime;

        if (m_Accumulator > maxAccumulatedTime)
            m_Accumulator = maxAccumulatedTime;
    }

    bool Time::FixedStep()
    {
        if (m_FixedTimeStep <= 0.0f)
        {
            m_InterpolationAlpha = 0.0f;
            return false;
        }

        if (m_Accumulator >= m_FixedTimeStep)
        {
            m_Accumulator -= m_FixedTimeStep;
            m_InterpolationAlpha = m_Accumulator / m_FixedTimeStep;
            return true;
        }

        m_InterpolationAlpha = m_Accumulator / m_FixedTimeStep;
        return false;
    }

    void Time::Wait()
    {
#if defined(__EMSCRIPTEN__)
        return;
#else
        if (m_MaxFPS <= 0)
            return;

        const auto targetFrameTime =
            std::chrono::duration<float>(1.0f / static_cast<float>(m_MaxFPS));

        const TimePoint targetFrameEnd =
            m_LastTime + std::chrono::duration_cast<Clock::duration>(targetFrameTime);

        const TimePoint now = Now();

        if (targetFrameEnd > now)
            std::this_thread::sleep_for(targetFrameEnd - now);
#endif
    }

    TimePoint Time::Now()
    {
        return Clock::now();
    }
}