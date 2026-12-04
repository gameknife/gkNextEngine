#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace NextWandering
{
    // Polls the loaded .scad file and its use/include dependency closure every 0.25 s.
    // Runs FLoaderRegistry::FindSceneSourceCheck before requesting a reload so a syntax
    // error never blanks the live viewport.
    class FLiveScadWatcher
    {
    public:
        void Open(const std::string& assetScenePath);
        void OnSceneLoaded();

        // Returns true if a valid edit was detected and the caller should request reload.
        bool Tick(float deltaSeconds, std::string& outReloadPath);

        const std::string& LoadPath() const { return loadPath_; }
        bool IsLive() const { return isLive_; }
        const std::string& LastError() const { return lastError_; }
        uint64_t RebuildCount() const { return rebuildCount_; }

    private:
        struct FFileStamp
        {
            std::filesystem::file_time_type WriteTime{};
            std::uintmax_t Size = 0;
        };

        void RefreshDependencyStamps(const std::vector<std::string>& deps);
        bool HasAnyDependencyChanged();

        std::string loadPath_;
        bool isLive_ = false;
        bool reloadPending_ = false;
        float pollAccumulator_ = 0.0f;
        uint64_t lastLoadSerial_ = 0;
        uint64_t rebuildCount_ = 0;
        std::string lastError_;
        std::vector<std::string> watchedFiles_;
        std::unordered_map<std::string, FFileStamp> stamps_;
    };
}
