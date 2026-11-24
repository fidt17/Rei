#include "pch.h"
#include "JoltRegistration.h"

#include <memory>

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/RegisterTypes.h>

namespace rei::physics::internal
{
    namespace
    {
        class JoltRegistration
        {
        public:
            JoltRegistration()
            {
                REI_THROW_IF(!JPH::VerifyJoltVersionID(), "Jolt library and headers use different build settings")
                JPH::RegisterDefaultAllocator();
                _factory = std::make_unique<JPH::Factory>();
                JPH::Factory::sInstance = _factory.get();
                JPH::RegisterTypes();
            }

            ~JoltRegistration()
            {
                JPH::UnregisterTypes();
                JPH::Factory::sInstance = nullptr;
            }

        private:
            std::unique_ptr<JPH::Factory> _factory;
        };
    }

    void InitializeJolt()
    {
        static const JoltRegistration registration;
    }
}
