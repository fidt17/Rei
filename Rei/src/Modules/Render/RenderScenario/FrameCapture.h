#pragma once
#include <functional>
#include <mutex>

#include "Common/Primitives.h"
#include "glad/glad.h"

struct GLFWwindow;

namespace rei::render
{
    using FrameCaptureCallback = std::function<void(const u8*, i32, i32)>;

    class FrameCapture
    {
    public:
        bool Request(const FrameCaptureCallback& callback);
        void Capture(GLFWwindow* target, GLenum readBuffer);
        void Close();

    private:
        std::mutex _mutex;
        FrameCaptureCallback _pending;
        bool _closed = false;
    };
}
