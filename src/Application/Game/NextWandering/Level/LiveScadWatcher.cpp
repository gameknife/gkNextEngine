#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LiveScadWatcher.hpp"

#include "Engine/Assets/Loaders/LoaderRegistry.hpp"

namespace NextWandering
{
    namespace
    {
        constexpr float kPollIntervalSeconds = 0.25f;

        bool TryStatFile(const std::string& path, std::filesystem::file_time_type& outTime, std::uintmax_t& outSize)
        {
            std::error_code ec;
            const std::filesystem::path p(path);
            if (!std::filesystem::exists(p, ec) || ec)
            {
                return false;
            }
            outTime = std::filesystem::last_write_time(p, ec);
            if (ec)
            {
                return false;
            }
            outSize = std::filesystem::file_size(p, ec);
            return !ec;
        }
    }

    void FLiveScadWatcher::Open(const std::string& assetScenePath)
    {
        loadPath_ = assetScenePath;
        isLive_ = false;
        reloadPending_ = false;
        lastError_.clear();
        watchedFiles_.clear();
        stamps_.clear();

#ifdef GK_NEXT_SOURCE_DIR
        const std::filesystem::path sourceCandidate = std::filesystem::path(GK_NEXT_SOURCE_DIR) / assetScenePath;
        std::error_code ec;
        if (std::filesystem::exists(sourceCandidate, ec) && !ec)
        {
            loadPath_ = sourceCandidate.generic_string();
            isLive_ = true;
            RefreshDependencyStamps({loadPath_});
            return;
        }
#endif
        std::error_code ec;
        if (std::filesystem::exists(assetScenePath, ec) && !ec)
        {
            loadPath_ = std::filesystem::absolute(assetScenePath, ec).generic_string();
            isLive_ = true;
            RefreshDependencyStamps({loadPath_});
        }
    }

    void FLiveScadWatcher::OnSceneLoaded()
    {
        reloadPending_ = false;
        lastError_.clear();

        Assets::FSceneSourceReport report;
        if (Assets::FLoaderRegistry::Get().FindLoadReport(loadPath_, report))
        {
            if (report.serial != lastLoadSerial_)
            {
                if (lastLoadSerial_ != 0)
                {
                    ++rebuildCount_;
                }
                lastLoadSerial_ = report.serial;
            }
            if (!report.dependencies.empty())
            {
                RefreshDependencyStamps(report.dependencies);
            }
        }
    }

    void FLiveScadWatcher::RefreshDependencyStamps(const std::vector<std::string>& deps)
    {
        watchedFiles_ = deps;
        stamps_.clear();
        for (const std::string& path : watchedFiles_)
        {
            FFileStamp stamp{};
            if (TryStatFile(path, stamp.WriteTime, stamp.Size))
            {
                stamps_[path] = stamp;
            }
        }
    }

    bool FLiveScadWatcher::HasAnyDependencyChanged()
    {
        bool changed = false;
        for (const std::string& path : watchedFiles_)
        {
            FFileStamp current{};
            if (!TryStatFile(path, current.WriteTime, current.Size))
            {
                continue;
            }
            const auto found = stamps_.find(path);
            if (found == stamps_.end() || found->second.WriteTime != current.WriteTime ||
                found->second.Size != current.Size)
            {
                stamps_[path] = current;
                changed = true;
            }
        }
        return changed;
    }

    bool FLiveScadWatcher::Tick(float deltaSeconds, std::string& outReloadPath)
    {
        if (!isLive_ || reloadPending_)
        {
            return false;
        }
        pollAccumulator_ += deltaSeconds;
        if (pollAccumulator_ < kPollIntervalSeconds)
        {
            return false;
        }
        pollAccumulator_ = 0.0f;

        if (!HasAnyDependencyChanged())
        {
            return false;
        }

        const auto* checkFn = Assets::FLoaderRegistry::Get().FindSceneSourceCheck(".scad");
        if (checkFn != nullptr)
        {
            Assets::FSceneSourceReport checkReport;
            if (!(*checkFn)(loadPath_, checkReport) || !checkReport.ok)
            {
                lastError_ = checkReport.error.empty() ? "SCAD syntax check failed" : checkReport.error;
                SPDLOG_WARN("[NextWandering] live SCAD check failed: {}", lastError_);
                return false;
            }
            if (!checkReport.dependencies.empty())
            {
                RefreshDependencyStamps(checkReport.dependencies);
            }
        }

        lastError_.clear();
        reloadPending_ = true;
        outReloadPath = loadPath_;
        return true;
    }
}
