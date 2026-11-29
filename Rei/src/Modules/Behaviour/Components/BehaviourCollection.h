#pragma once

struct BehaviourCollection
{
    std::vector<i32> Behaviours {};
    std::vector<i32> Updates {};
    std::vector<i32> FixedUpdates {};
    std::vector<i32> SelectedGizmos {};
};
EXPORT_COMPONENT(BehaviourCollection)