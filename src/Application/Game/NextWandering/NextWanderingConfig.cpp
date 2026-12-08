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
            PlayerRigPath = root.value("playerRig", PlayerRigPath);

            if (root.contains("shot") && root["shot"].is_object())
            {
                const auto& s = root["shot"];
                Shot.PathName = s.value("pathName", Shot.PathName);
                Shot.DurationSeconds = s.value("durationSeconds", Shot.DurationSeconds);
                Shot.HandoffDurationSeconds = s.value("handoffDurationSeconds", Shot.HandoffDurationSeconds);
                Shot.LetterboxAspect = s.value("letterboxAspect", Shot.LetterboxAspect);
                if (s.contains("beatTimes") && s["beatTimes"].is_array() && !s["beatTimes"].empty())
                {
                    Shot.BeatTimes.clear();
                    for (const auto& t : s["beatTimes"])
                    {
                        Shot.BeatTimes.push_back(t.get<float>());
                    }
                }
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
                const auto& b = root["bounds"];
                if (b.contains("min") && b["min"].is_array() && b["min"].size() >= 2)
                {
                    Bounds.Min = {b["min"][0].get<float>(), b["min"][1].get<float>()};
                }
                if (b.contains("max") && b["max"].is_array() && b["max"].size() >= 2)
                {
                    Bounds.Max = {b["max"][0].get<float>(), b["max"][1].get<float>()};
                }
                Bounds.WarningMarginMeters = b.value("warningMarginMeters", Bounds.WarningMarginMeters);
                Bounds.TowBackMeters = b.value("towBackMeters", Bounds.TowBackMeters);
            }
            return true;
        }
        catch (const std::exception& ex)
        {
            SPDLOG_ERROR("[NextWandering] failed parsing config '{}': {}", assetPath, ex.what());
            return false;
        }
    }
}
