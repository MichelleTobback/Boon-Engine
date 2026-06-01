#pragma once

#include "Renderer/RHI/RHIDevice.h"

#include <memory>

namespace Boon
{
    class RHIContext final
    {
    public:
        static void Init();
        static void Shutdown();

        static RHIDevice& GetDevice();
        static RHIDevice* TryGetDevice();

    private:
        static std::unique_ptr<RHIDevice> s_Device;
    };
}