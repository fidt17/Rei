#include "pch.h"
#include "FrameCapture.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "Common/Profiling/ProfileMarkers.h"
#include "glfw/glfw3.h"

namespace rei::render
{
    bool FrameCapture::Request(const FrameCaptureCallback& callback)
    {
        if (!callback) return false;

        std::scoped_lock lock(_mutex);
        if (_closed || _pending) return false;

        _pending = callback;
        return true;
    }

    void FrameCapture::Capture(GLFWwindow* target, const GLenum readBuffer)
    {
        FrameCaptureCallback callback;
        {
            std::scoped_lock lock(_mutex);
            callback = std::exchange(_pending, {});
        }

        if (!callback) return;
        REI_PROFILE_SCOPE(profiling::markers::CAPTURE.Id);
        i32 width = 0;
        i32 height = 0;
        glfwGetFramebufferSize(target, &width, &height);
        if (width <= 0 || height <= 0)
        {
            callback(nullptr, 0, 0);
            return;
        }

        const auto rowSize = static_cast<size_t>(width) * 4;
        std::vector<u8> pixels(rowSize * static_cast<size_t>(height));
        glReadBuffer(readBuffer);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

        for (i32 y = 0; y < height / 2; ++y)
        {
            auto* top = pixels.data() + rowSize * y;
            auto* bottom = pixels.data() + rowSize * (height - y - 1);
            std::swap_ranges(top, top + rowSize, bottom);
        }

        callback(pixels.data(), width, height);
    }

    void FrameCapture::Close()
    {
        FrameCaptureCallback callback;
        {
            std::scoped_lock lock(_mutex);
            _closed = true;
            callback = std::exchange(_pending, {});
        }

        if (callback) callback(nullptr, 0, 0);
    }
}
