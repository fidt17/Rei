#include "pch.h"
#include "AssetManager.h"

namespace rei::assets
{
    AssetManager::AssetManager()
    {
        _map.Initialize();
    }

    AssetManager::~AssetManager()
    {
        UnloadAllAssets();
    }

    bool AssetManager::FlushDeferredPostLoads(const std::function<void(f32)>& onProgress)
    {
        LOG_DEBUG("Flushing deferred post loads");
        return _postLoadHandler.Flush(onProgress);
    }

    void AssetManager::UnloadAllAssets()
    {
        struct UnloadGuard
        {
            explicit UnloadGuard(std::atomic<bool>& flagRef)
                : flag(flagRef)
            {
                flag.store(true);
            }

            ~UnloadGuard()
            {
                flag.store(false);
            }

            std::atomic<bool>& flag;
        };

        UnloadGuard unloadGuard(_isUnloadingAllAssets);
        {
            const std::scoped_lock lock(_dataPreviewMutex);
            _dataPreviews.clear();
        }

        const auto assetsToUnload = _registry->ReleaseAllLoadedAssets();
        for (const auto& asset : assetsToUnload)
        {
            const auto typeName = common::logging::utility::SimplifyTypeName(asset.Type.name());
            LOG_DEBUG("Asset unloaded id={} type={} size={}", asset.Id, typeName, common::logging::utility::FormatSize(asset.Size))
        }
    }

    void AssetManager::QueueDataPreview(std::string id, std::string json)
    {
        const std::scoped_lock lock(_dataPreviewMutex);
        if (_isUnloadingAllAssets.load()) return;
        _dataPreviews.insert_or_assign(std::move(id), std::move(json));
    }

    void AssetManager::DiscardDataPreview(const std::string& id)
    {
        const std::scoped_lock lock(_dataPreviewMutex);
        _dataPreviews.erase(id);
    }

    void AssetManager::ApplyDataPreviews()
    {
        decltype(_dataPreviews) previews;
        {
            const std::scoped_lock lock(_dataPreviewMutex);
            if (_dataPreviews.empty()) return;
            previews.swap(_dataPreviews);
        }

        for (const auto& [id, json] : previews)
        {
            const auto data = nlohmann::json::parse(json, nullptr, false);
            if (!data.is_object()) continue;
            try
            {
                TrySetLoadedAssetData(id, data);
            }
            catch (const std::exception& error)
            {
                LOG_ERROR("Asset preview failed for '{}': {}", id, error.what())
            }
        }
    }

    void AssetManager::DeleteTmpFiles()
    {
        _tmpStorage.DeleteAll();
    }

    i64 AssetManager::GetLoadedAssetsSize() const
    {
        return _registry->GetLoadedAssetsSize();
    }

    i32 AssetManager::GetLoadedAssetCount() const
    {
        const auto records = _registry->GetAllRecords();
        i32 loadedCount = 0;
        for (const auto& record : records)
        {
            if (record == nullptr || record->State != AssetState::Loaded) continue;

            loadedCount++;
        }

        return loadedCount;
    }

    IAssetDataAccessor* AssetManager::FindLoadedAssetDataAccessor(const std::string& id) const
    {
        const auto record = _registry->FindRecord(id);
        if (record == nullptr || record->State != AssetState::Loaded || record->Value == nullptr) return nullptr;

        return record->DataAccessor.get();
    }

    nlohmann::json AssetManager::InspectLoadedAsset(const std::string& id) const
    {
        const auto record = _registry->FindRecord(id);
        if (record == nullptr || record->State != AssetState::Loaded || record->Value == nullptr)
            return {{"status", "unloaded"}, {"values", nullptr}};
        if (record->DataAccessor == nullptr) return {{"status", "unsupported"}, {"values", nullptr}};
        nlohmann::json data;
        if (!record->DataAccessor->TryGetData(data)) return {{"status", "read_failed"}, {"values", nullptr}};
        return {{"status", "loaded"}, {"values", std::move(data)}};
    }

    bool AssetManager::TryGetLoadedAssetData(const std::string& id, nlohmann::json& data) const
    {
        const auto accessor = FindLoadedAssetDataAccessor(id);
        return accessor != nullptr && accessor->TryGetData(data);
    }

    bool AssetManager::TrySetLoadedAssetData(const std::string& id, const nlohmann::json& data)
    {
        const auto accessor = FindLoadedAssetDataAccessor(id);
        return accessor != nullptr && accessor->TrySetData(data);
    }
}
