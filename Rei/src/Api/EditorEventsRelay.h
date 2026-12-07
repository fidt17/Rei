#pragma once
#include "EditorInputEvent.h"
#include "Modules/Render/Modules/Overlay/GridRenderModule.h"

namespace rei::api
{
    class EditorEventsRelay
    {
    public:
        REI_EVENT(const render::GridRenderSettings&) GridRenderSettingsReceivedEvent;
        REI_EVENT(bool) UiRenderingEnabledReceivedEvent;
        REI_EVENT(const EditorInputEvent&) EditorInputReceivedEvent;
        REI_EVENT(u64) EditorActionRecordedEvent;
    };
}
