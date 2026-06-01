#pragma once

#include "Input/InputActionMap.h"

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Boon
{
    class InputComponent
    {
    public:
        using ActionDelegate = std::function<void()>;
        using Axis1DDelegate = std::function<void(float)>;
        using Axis2DDelegate = std::function<void(glm::vec2)>;

        InputActionMap ActionMap;

        void BindAction(const std::string& name, ActionDelegate callback);
        void BindAxis1D(const std::string& name, Axis1DDelegate callback);
        void BindAxis2D(const std::string& name, Axis2DDelegate callback);

        void Update(Input& input);

    private:
        bool IsBindingTriggered(Input& input, const InputBinding& binding) const;
        float ReadAxis1D(Input& input, const InputBinding& binding) const;
        glm::vec2 ReadAxis2D(Input& input, const InputBinding& binding) const;

    private:
        std::unordered_map<std::string, std::vector<ActionDelegate>> m_ActionDelegates;
        std::unordered_map<std::string, std::vector<Axis1DDelegate>> m_Axis1DDelegates;
        std::unordered_map<std::string, std::vector<Axis2DDelegate>> m_Axis2DDelegates;
    };
}