#include "pch.h"
#include "CollisionLayerConfiguration.h"

#include <algorithm>

#include "Modules/Physics/Backend/IPhysicsBackend.h"

namespace rei::physics
{
    bool CollisionLayerConfiguration::Configure(const std::string_view rules, internal::IPhysicsBackend& backend)
    {
        if (_configured) return false;
        if (rules.empty()) return true;

        const auto json = nlohmann::json::parse(rules, nullptr, false);
        if (!json.is_object() || !json.contains("layers") || !json["layers"].is_array() ||
            !json.contains("disabled") || !json["disabled"].is_array()) return false;

        const auto readId = [](const nlohmann::json& value) -> std::optional<u8>
        {
            if (!value.is_number_integer()) return std::nullopt;
            const auto id = value.get<i64>();
            if (id < 0 || id >= SLOT_COUNT) return std::nullopt;
            return static_cast<u8>(id);
        };

        auto names = _names;
        for (const auto& layer : json["layers"])
        {
            if (!layer.is_object() || !layer.contains("id") || !layer.contains("name") || !layer["name"].is_string() ||
                layer["name"].get_ref<const std::string&>().empty()) return false;
            const auto id = readId(layer["id"]);
            if (!id.has_value() || *id < FIRST_USER_LAYER || !names[*id].empty()) return false;
            const auto& name = layer["name"].get_ref<const std::string&>();
            if (std::find(names.begin(), names.end(), name) != names.end()) return false;
            names[*id] = name;
        }

        std::vector<std::pair<u8, u8>> disabled;
        for (const auto& pair : json["disabled"])
        {
            if (!pair.is_array() || pair.size() != 2) return false;
            const auto first = readId(pair[0]);
            const auto second = readId(pair[1]);
            if (!first.has_value() || !second.has_value() || names[*first].empty() || names[*second].empty()) return false;
            disabled.emplace_back(*first, *second);
        }

        for (const auto& [first, second] : disabled) backend.DisableLayerPair(first, second);
        _names = std::move(names);
        _configured = true;
        return true;
    }

    u8 CollisionLayerConfiguration::Resolve(const i32 id) const
    {
        if (id < 0 || id >= SLOT_COUNT || _names[id].empty()) return 0;
        return static_cast<u8>(id);
    }

    u32 CollisionLayerConfiguration::BuildMask(const std::initializer_list<std::string_view> layerNames) const
    {
        u32 mask = 0;
        for (const auto name : layerNames)
        {
            if (name.empty()) continue;
            const auto layer = std::find(_names.begin(), _names.end(), name);
            if (layer != _names.end()) mask |= u32{1} << (layer - _names.begin());
        }
        return mask;
    }
}
