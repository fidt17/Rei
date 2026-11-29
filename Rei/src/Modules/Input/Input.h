#pragma once
#include "GLFW/glfw3.h"
#include "SimulatedInput.h"
#include "Common/Math/Vector2.h"

namespace rei
{
    struct MouseState
    {
        f32 X = 0;
        f32 Y = 0;
        i32 Width = 0;
        i32 Height = 0;
        bool HasFocus = false;
        bool IsHovered = false;
    };

    class Input {
    public:
        static void SetSource(GLFWwindow* window);
        static void ClearSource(GLFWwindow* window);
        static u64 GetSourceRevision() { return _sourceRevision; }
        static void Update();
        REI_API static void StartSimulation(const std::shared_ptr<SimulatedInput>& input);
        static void StepSimulation();
        static void CancelSimulation();
    
        REI_API static bool IsKeyDown(i32 key);
        REI_API static bool IsKeyUp(i32 key);
        REI_API static bool IsKeyPressed(i32 key);
        REI_API static bool IsKeyReleased(i32 key);
    
        REI_API static bool IsMouseButtonDown(i32 button);
        REI_API static bool IsMouseButtonUp(i32 button);
        REI_API static bool IsMouseButtonPressed(i32 button);
        REI_API static bool IsMouseButtonReleased(i32 button);
    
        REI_API static f64 GetMouseX();
        REI_API static f64 GetMouseY();
        REI_API static void GetMousePosition(f32& x, f32& y);
        // Read on the engine thread. Coordinates and dimensions share window-local units.
        REI_API static MouseState GetMouseState();
        // Use on the engine thread. Capture requires a focused input window.
        REI_API static bool SetMouseCaptured(bool captured);
        REI_API static bool IsMouseCaptured();
        REI_API static math::Vector2 GetMouseDelta();
    
        REI_API static f64 GetScrollX();
        REI_API static f64 GetScrollY();

    private:
        inline static std::shared_ptr<SimulatedInput> _simulation;
        static void FinishSimulation(i32 result);
        static i32 GetModifiers();
        inline static GLFWwindow* _window = nullptr;
        inline static u64 _sourceRevision = 0;

        inline static std::array<bool, GLFW_KEY_LAST> _currentKeyStates { };
        inline static std::array<bool, GLFW_KEY_LAST> _previousKeyStates { };

        inline static std::array<bool, GLFW_MOUSE_BUTTON_LAST> _currentMouseStates { };
        inline static std::array<bool, GLFW_MOUSE_BUTTON_LAST> _previousMouseStates { };

        inline static f32 _mouseX = 0;
        inline static f32 _mouseY = 0;
        inline static bool _mouseCaptured = false;
        inline static glm::dvec2 _capturePosition{0.0};
        inline static math::Vector2 _mouseDelta{};

        inline static f32 _scrollX = 0;
        inline static f32 _scrollY = 0;
    
        static void KeyCallback(GLFWwindow* window, i32 key, i32 scancode, i32 action, i32 mods);
        static void MouseButtonCallback(GLFWwindow* window, i32 button, i32 action, i32 mods);
        static void FocusCallback(GLFWwindow* window, i32 focused);
        static void MousePositionCallback(GLFWwindow* window, f64 xPos, f64 yPos);
        static void ScrollCallback(GLFWwindow* window, f64 xOffset, f64 yOffset);
    }; 
}
