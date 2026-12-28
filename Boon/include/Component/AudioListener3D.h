#pragma once
#include "Core/Boon.h"

namespace Boon
{
    BCLASS(Name = "Audio listener 3D")
    struct AudioListener3D final
    {
        BPROPERTY()
        bool Active = true;
    };
}
