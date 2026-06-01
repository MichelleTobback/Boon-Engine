#include "Renderer/RHI/RHIContext.h"

#include "Platform/OpenGL/Common/OpenGLDevice.h"

#include "Core/Assert.h"

namespace Boon
{
    std::unique_ptr<RHIDevice> RHIContext::s_Device = nullptr;

    void RHIContext::Init()
    {
        if (s_Device)
            return;

#if defined(BOON_PLATFORM_WEB) || defined(BOON_PLATFORM_ANDROID)
        s_Device = std::make_unique<OpenGLDevice>(RHIBackend::OpenGLES);
#else
        s_Device = std::make_unique<OpenGLDevice>(RHIBackend::OpenGL);
#endif
    }

    void RHIContext::Shutdown()
    {
        s_Device.reset();
    }

    RHIDevice& RHIContext::GetDevice()
    {
        BN_ASSERT(s_Device, "RHIContext was not initialized");
        return *s_Device;
    }

    RHIDevice* RHIContext::TryGetDevice()
    {
        return s_Device.get();
    }
}