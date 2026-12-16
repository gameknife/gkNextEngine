#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include <nlohmann/json.hpp>

namespace NextWandering
{
    class FShiftStore
    {
    public:
        enum class EStatus { Empty, Ready, Backup, Invalid, Newer, Failed };

        void Open(const std::filesystem::path& directory);
        bool Reset();
        bool Commit(const std::string& take, const nlohmann::json& state);
        bool UseBackup();
        bool Blocked() const { return Status == EStatus::Invalid || Status == EStatus::Newer; }
        std::string LastTake() const { return data_.value("last", "surface"); }
        const nlohmann::json* Find(const std::string& take) const;
        EStatus Status = EStatus::Empty;

    private:
        std::filesystem::path directory_;
        nlohmann::json data_ = nlohmann::json::object();
        bool useBackup_ = false;
    };
}
