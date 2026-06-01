#pragma once

namespace Boon
{
	namespace Touch
	{
        enum class Gesture
        {
            Tap,
            DoubleTap,
            TripleTap,
            LongPress,
            Swipe,
            Pinch,
            Rotate
        };

        enum class Axis2D
        {
            VirtualJoystick,
            Position,
            Swipe,
            PinchDelta,
            RotationDelta
        };
	}
}