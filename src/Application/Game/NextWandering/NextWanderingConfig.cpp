#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"

#include "Engine/Utilities/FileHelper.hpp"

#include <nlohmann/json.hpp>

namespace NextWandering
{
    namespace
    {
        glm::vec3 ReadVec3(const nlohmann::json& j, const char* key, const glm::vec3& fallback)
        {
            if (!j.contains(key) || !j[key].is_array() || j[key].size() < 3)
            {
                return fallback;
            }
            return glm::vec3(j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>());
        }

        FSurfaceParams ReadSurface(const nlohmann::json& j, const char* key, const FSurfaceParams& fallback)
        {
            if (!j.contains(key) || !j[key].is_object())
            {
                return fallback;
            }
            const auto& s = j[key];
            FSurfaceParams out = fallback;
            out.LongFriction = s.value("longFriction", out.LongFriction);
            out.LatFriction = s.value("latFriction", out.LatFriction);
            out.Drag = s.value("drag", out.Drag);
            out.SinkMeters = s.value("sinkMeters", out.SinkMeters);
            return out;
        }

        void ReadShot(const nlohmann::json& s, FShotConfig& shot)
        {
            shot.PathName = s.value("pathName", shot.PathName);
            shot.DurationSeconds = s.value("durationSeconds", shot.DurationSeconds);
            shot.HandoffDurationSeconds = s.value("handoffDurationSeconds", shot.HandoffDurationSeconds);
            shot.LetterboxAspect = s.value("letterboxAspect", shot.LetterboxAspect);
            if (s.contains("beatTimes") && s["beatTimes"].is_array() && !s["beatTimes"].empty())
            {
                shot.BeatTimes.clear();
                for (const auto& t : s["beatTimes"])
                {
                    shot.BeatTimes.push_back(t.get<float>());
                }
            }
        }

        void ReadBounds(const nlohmann::json& b, FBoundsConfig& bounds)
        {
            if (b.contains("min") && b["min"].is_array() && b["min"].size() >= 2)
            {
                bounds.Min = {b["min"][0].get<float>(), b["min"][1].get<float>()};
            }
            if (b.contains("max") && b["max"].is_array() && b["max"].size() >= 2)
            {
                bounds.Max = {b["max"][0].get<float>(), b["max"][1].get<float>()};
            }
            bounds.WarningMarginMeters = b.value("warningMarginMeters", bounds.WarningMarginMeters);
            bounds.TowBackMeters = b.value("towBackMeters", bounds.TowBackMeters);
            bounds.FloorY = b.value("floorY", bounds.FloorY);
            if (const auto pit = b.find("pit"); pit != b.end() && pit->is_object())
            {
                if (pit->contains("center") && (*pit)["center"].is_array() && (*pit)["center"].size() >= 2)
                    bounds.PitCenter = {(*pit)["center"][0].get<float>(), (*pit)["center"][1].get<float>()};
                bounds.PitRadius = pit->value("radius", bounds.PitRadius);
                bounds.PitFloorY = pit->value("floorY", bounds.PitFloorY);
            }
        }

        glm::vec2 ReadVec2(const nlohmann::json& j, const char* key, const glm::vec2& fallback)
        {
            if (j.contains(key) && j[key].is_array() && j[key].size() >= 2)
            {
                return {j[key][0].get<float>(), j[key][1].get<float>()};
            }
            return fallback;
        }

        void ReadMapArea(const nlohmann::json& m, FMapAreaConfig& map)
        {
            map.Min = ReadVec2(m, "min", map.Min);
            map.Max = ReadVec2(m, "max", map.Max);
            map.PitCenter = ReadVec2(m, "pitCenter", map.PitCenter);
            map.PitRadius = m.value("pitRadius", map.PitRadius);
            map.PitBelowY = m.value("pitBelowY", map.PitBelowY);
        }

        std::string FileNameOf(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }
    }

    int FConfig::FindTake(const std::string& id) const
    {
        for (size_t i = 0; i < Takes.size(); ++i)
        {
            if (Takes[i].Id == id)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    int FConfig::FindTakeByScene(const std::string& scenePath) const
    {
        const std::string name = FileNameOf(scenePath);
        for (size_t i = 0; i < Takes.size(); ++i)
        {
            if (!name.empty() && FileNameOf(Takes[i].ScenePath) == name)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    int FConfig::FindTakeByLevel(const std::string& scenePath) const
    {
        const std::string name = FileNameOf(scenePath);
        for (size_t i = 0; i < Takes.size(); ++i)
        {
            if (!name.empty() && FileNameOf(Takes[i].LevelPath) == name)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void FConfig::SelectTake(int index)
    {
        if (index < 0 || index >= static_cast<int>(Takes.size()))
        {
            return;
        }
        const FTakeConfig& take = Takes[static_cast<size_t>(index)];
        ActiveTake = index;
        ScenePath = take.ScenePath;
        LevelPath = take.LevelPath;
        Shot = take.Shot;
        Music = take.Music;
        Bounds = take.Bounds;
        Contracts = take.Contracts;
        Map = take.Map;
    }

    const std::string& FConfig::TakeId() const
    {
        static const std::string fallback = "surface";
        return ActiveTake >= 0 && ActiveTake < static_cast<int>(Takes.size())
            ? Takes[static_cast<size_t>(ActiveTake)].Id : fallback;
    }

    bool FConfig::Load(const std::string& assetPath)
    {
        std::vector<uint8_t> bytes;
        if (!Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(assetPath, bytes))
        {
            SPDLOG_WARN("[NextWandering] config '{}' not found; using built-in defaults", assetPath);
            return false;
        }

        try
        {
            const nlohmann::json root = nlohmann::json::parse(bytes.begin(), bytes.end());
            ScenePath = root.value("scene", ScenePath);
            LevelPath = root.value("level", LevelPath);
            PlayerRigPath = root.value("playerRig", PlayerRigPath);

            if (root.contains("shot") && root["shot"].is_object())
            {
                ReadShot(root["shot"], Shot);
            }

            if (root.contains("atmosphere") && root["atmosphere"].is_object())
            {
                const auto& a = root["atmosphere"];
                Atmosphere.SkyIdx = a.value("skyIdx", Atmosphere.SkyIdx);
                Atmosphere.SkyIntensity = a.value("skyIntensity", Atmosphere.SkyIntensity);
                Atmosphere.SkyColor = ReadVec3(a, "skyColor", Atmosphere.SkyColor);
                Atmosphere.SunIntensity = a.value("sunIntensity", Atmosphere.SunIntensity);
                Atmosphere.SunColor = ReadVec3(a, "sunColor", Atmosphere.SunColor);
                Atmosphere.SunRotation = a.value("sunRotation", Atmosphere.SunRotation);
                Atmosphere.SunElevationDeg = a.value("sunElevationDeg", Atmosphere.SunElevationDeg);
                Atmosphere.HeightFogEnabled = a.value("heightFogEnabled", Atmosphere.HeightFogEnabled);
                Atmosphere.FogColor = ReadVec3(a, "fogColor", Atmosphere.FogColor);
                Atmosphere.FogRadiance = a.value("fogRadiance", Atmosphere.FogRadiance);
                Atmosphere.FogDensity = a.value("fogDensity", Atmosphere.FogDensity);
                Atmosphere.FogHeightFalloff = a.value("fogHeightFalloff", Atmosphere.FogHeightFalloff);
                Atmosphere.FogBaseHeight = a.value("fogBaseHeight", Atmosphere.FogBaseHeight);
                Atmosphere.FogStartDistance = a.value("fogStartDistance", Atmosphere.FogStartDistance);
                Atmosphere.FogMaxOpacity = a.value("fogMaxOpacity", Atmosphere.FogMaxOpacity);
                Atmosphere.GameplayFogDensity = std::max(0.0f, a.value("gameplayFogDensity", Atmosphere.GameplayFogDensity));
                Atmosphere.GameplayFogStartDistance = std::max(0.0f, a.value("gameplayFogStartDistance", Atmosphere.GameplayFogStartDistance));
                Atmosphere.BloomIntensity = a.value("bloomIntensity", Atmosphere.BloomIntensity);
                Atmosphere.BloomThreshold = a.value("bloomThreshold", Atmosphere.BloomThreshold);
            }

            if (root.contains("vehicle") && root["vehicle"].is_object())
            {
                const auto& v = root["vehicle"];
                Vehicle.MassKg = v.value("massKg", Vehicle.MassKg);
                Vehicle.ChassisHalfExtent = ReadVec3(v, "chassisHalfExtent", Vehicle.ChassisHalfExtent);
                Vehicle.CenterOfMassOffset = ReadVec3(v, "centerOfMassOffset", Vehicle.CenterOfMassOffset);
                Vehicle.MaxSteerAngleDeg = v.value("maxSteerAngleDeg", Vehicle.MaxSteerAngleDeg);
                Vehicle.SecondAxleSteerScale = v.value("secondAxleSteerScale", Vehicle.SecondAxleSteerScale);
                Vehicle.SteerRate = v.value("steerRate", Vehicle.SteerRate);
                Vehicle.SteerReturnRate = v.value("steerReturnRate", Vehicle.SteerReturnRate);
                if (v.contains("axleX") && v["axleX"].is_array() && v["axleX"].size() == 4)
                {
                    for (size_t i = 0; i < 4; ++i)
                    {
                        Vehicle.AxleX[i] = v["axleX"][i].get<float>();
                    }
                }
                Vehicle.TrackHalfWidth = v.value("trackHalfWidth", Vehicle.TrackHalfWidth);
                Vehicle.WheelMountY = v.value("wheelMountY", Vehicle.WheelMountY);
                Vehicle.WheelRadius = v.value("wheelRadius", Vehicle.WheelRadius);
                Vehicle.WheelWidth = v.value("wheelWidth", Vehicle.WheelWidth);
                Vehicle.WheelInertia = v.value("wheelInertia", Vehicle.WheelInertia);
                Vehicle.WheelAngularDamping = v.value("wheelAngularDamping", Vehicle.WheelAngularDamping);
                Vehicle.MaxBrakeTorqueNm = v.value("maxBrakeTorqueNm", Vehicle.MaxBrakeTorqueNm);
                Vehicle.MaxHandBrakeTorqueNm = v.value("maxHandBrakeTorqueNm", Vehicle.MaxHandBrakeTorqueNm);
                Vehicle.SuspensionMin = v.value("suspensionMin", Vehicle.SuspensionMin);
                Vehicle.SuspensionMax = v.value("suspensionMax", Vehicle.SuspensionMax);
                Vehicle.FrontSuspensionFrequency = v.value("frontSuspensionFrequency", Vehicle.FrontSuspensionFrequency);
                Vehicle.RearSuspensionFrequency = v.value("rearSuspensionFrequency", Vehicle.RearSuspensionFrequency);
                Vehicle.SuspensionDamping = v.value("suspensionDamping", Vehicle.SuspensionDamping);
                Vehicle.FrontAntiRoll = v.value("frontAntiRoll", Vehicle.FrontAntiRoll);
                Vehicle.RearAntiRoll = v.value("rearAntiRoll", Vehicle.RearAntiRoll);
                Vehicle.MaxTorqueNm = v.value("maxTorqueNm", Vehicle.MaxTorqueNm);
                Vehicle.DifferentialRatio = v.value("differentialRatio", Vehicle.DifferentialRatio);
                Vehicle.LowGearMaxSpeedMps = v.value("lowGearMaxSpeedMps", Vehicle.LowGearMaxSpeedMps);
                Vehicle.HighGearTargetSpeedMps = v.value("highGearTargetSpeedMps", Vehicle.HighGearTargetSpeedMps);
                Vehicle.HighGearStallSpeedMps = v.value("highGearStallSpeedMps", Vehicle.HighGearStallSpeedMps);
                Vehicle.FuelCapacityL = v.value("fuelCapacityL", Vehicle.FuelCapacityL);
                Vehicle.FuelIdleRateLps = v.value("fuelIdleRateLps", Vehicle.FuelIdleRateLps);
                Vehicle.FuelThrottleRateLps = v.value("fuelThrottleRateLps", Vehicle.FuelThrottleRateLps);
                Vehicle.FuelAwdMultiplier = v.value("fuelAwdMultiplier", Vehicle.FuelAwdMultiplier);
                Vehicle.FuelSlipPenaltyLps = v.value("fuelSlipPenaltyLps", Vehicle.FuelSlipPenaltyLps);
            }

            if (root.contains("surfaces") && root["surfaces"].is_object())
            {
                const auto& sf = root["surfaces"];
                Surfaces.PackedRoad = ReadSurface(sf, "packedRoad", Surfaces.PackedRoad);
                Surfaces.BlackIce = ReadSurface(sf, "blackIce", Surfaces.BlackIce);
                Surfaces.ShallowSnow = ReadSurface(sf, "shallowSnow", Surfaces.ShallowSnow);
                Surfaces.DeepSnow = ReadSurface(sf, "deepSnow", Surfaces.DeepSnow);
            }

            if (root.contains("winch") && root["winch"].is_object())
            {
                const auto& w = root["winch"];
                Winch.MaxRangeMeters = w.value("maxRangeMeters", Winch.MaxRangeMeters);
                Winch.MaxForceNewtons = w.value("maxForceNewtons", Winch.MaxForceNewtons);
                Winch.HoldDamping = w.value("holdDamping", Winch.HoldDamping);
                Winch.ReelSpeedMps = w.value("reelSpeedMps", Winch.ReelSpeedMps);
            }

            if (root.contains("bounds") && root["bounds"].is_object())
            {
                ReadBounds(root["bounds"], Bounds);
            }
            Contracts = root.value("contracts", Contracts);
            if (root.contains("map") && root["map"].is_object())
            {
                ReadMapArea(root["map"], Map);
            }

            // The root keys are the first take; `takes` adds the others, each starting from it.
            Takes.clear();
            FTakeConfig surface{};
            surface.ScenePath = ScenePath;
            surface.LevelPath = LevelPath;
            surface.Shot = Shot;
            surface.Bounds = Bounds;
            surface.Contracts = Contracts;
            surface.Map = Map;
            Takes.push_back(surface);
            if (root.contains("takes") && root["takes"].is_array())
            {
                for (const auto& t : root["takes"])
                {
                    if (!t.is_object() || !t.contains("id"))
                    {
                        continue;
                    }
                    FTakeConfig take = surface;
                    take.Id = t.value("id", take.Id);
                    take.ScenePath = t.value("scene", take.ScenePath);
                    // A take with a film of its own but no level plays its shift in the film scene.
                    take.LevelPath = t.value("level", t.contains("scene") ? std::string{} : take.LevelPath);
                    take.Music = t.value("music", take.Music);
                    if (t.contains("shot") && t["shot"].is_object())
                    {
                        ReadShot(t["shot"], take.Shot);
                    }
                    if (t.contains("bounds") && t["bounds"].is_object())
                    {
                        ReadBounds(t["bounds"], take.Bounds);
                    }
                    take.Contracts = t.value("contracts", take.Contracts);
                    if (t.contains("map") && t["map"].is_object())
                    {
                        ReadMapArea(t["map"], take.Map);
                    }
                    if (FindTake(take.Id) < 0)
                    {
                        Takes.push_back(std::move(take));
                    }
                }
            }
            SelectTake(0);
            return true;
        }
        catch (const std::exception& ex)
        {
            SPDLOG_ERROR("[NextWandering] failed parsing config '{}': {}", assetPath, ex.what());
            return false;
        }
    }
}
