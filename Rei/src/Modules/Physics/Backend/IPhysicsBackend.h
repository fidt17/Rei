#pragma once

#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Modules/Physics/Bodies/StaticBoxSettings.h"

namespace rei::physics::internal
{
    enum class BodyOperationStatus
    {
        Success,
        InvalidHandle,
        InvalidLayer,
        CapacityExceeded,
        BackendFailure
    };

    class IPhysicsBackend
    {
    public:
        virtual ~IPhysicsBackend() = default;

        // The service assigns handles and validates geometry before dispatch.
        virtual BodyOperationStatus AddStaticBox(BodyHandle body, const StaticBoxSettings& box) = 0;
        virtual BodyOperationStatus SetBodyTransform(BodyHandle body, const BodyTransform& transform) = 0;
        virtual BodyOperationStatus RemoveBody(BodyHandle body) = 0;
    };
}
