#pragma once

#include <array>
#include <filesystem>
#include <fstream>

#include "NativeRenderPipelineFixture.h"

namespace rei::tests
{
    inline void SaveCapture(const char* name, const CapturedFrame& frame)
    {
        std::array<wchar_t, 32768> directory{};
        const auto size = GetEnvironmentVariableW(L"REI_NATIVE_TEST_RUN_DIR", directory.data(), static_cast<DWORD>(directory.size()));
        if (size == 0 || size >= directory.size()) return;

        std::ofstream output(std::filesystem::path(directory.data()) / name, std::ios::binary);
        output << "P6\n" << frame.Width << ' ' << frame.Height << "\n255\n";
        for (size_t i = 0; i < frame.Pixels.size(); i += 4)
            output.write(reinterpret_cast<const char*>(frame.Pixels.data() + i), 3);
        REQUIRE(output.good());
    }
}
