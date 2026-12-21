#pragma once
#include "Serialization/BinarySerializer.h"
#include "Scene/GameObject.h"

namespace Boon
{
    class IRepSerializer
    {
    public:
        virtual ~IRepSerializer() = default;

        virtual bool IsDirty(GameObject obj) = 0;
        virtual void Serialize(BinarySerializer& ser, GameObject obj) = 0;
        virtual void Deserialize(BinarySerializer& ser, GameObject obj) = 0;
        // Override for serializers that normally emit only a delta.
        virtual void SerializeFull(BinarySerializer& ser, GameObject obj) { Serialize(ser, obj); }
    };
}
