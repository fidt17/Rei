#pragma once

#include "Common/Primitives.h"
#include "Ecs/Entity.h"
#include "glm/mat4x4.hpp"
#include <vector>

namespace rei
{
    class Transform;

    namespace render
    {
        class FrameModelMatrices
        {
        private:
            struct Entry
            {
                glm::mat4 Matrix{1};
                u64 Frame = 0;
                ecs::EntityGen Generation = 0;
            };

        public:
            class Scope
            {
            public:
                explicit Scope(FrameModelMatrices& matrices) : _matrices(matrices)
                {
                    ++_matrices._frame;
                    _matrices._active = true;
                }

                ~Scope() { _matrices._active = false; }
                Scope(const Scope&) = delete;
                Scope& operator=(const Scope&) = delete;

            private:
                FrameModelMatrices& _matrices;
            };

            glm::mat4 Get(const Transform& transform);

        private:
            std::vector<Entry> _entries;
            u64 _frame = 0;
            bool _active = false;
        };
    }
}
