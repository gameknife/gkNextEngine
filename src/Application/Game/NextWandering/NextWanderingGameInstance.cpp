#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Platform/UserPaths.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Application/Game/NextWandering/Shot/AntarcticStages.hpp"
#include "Application/Game/NextWandering/Shot/AntarcticTake.hpp"
#include "Application/Game/NextWandering/Shot/CameraShake.hpp"
#include "Application/Game/NextWandering/Shot/ShotStages.hpp"
#include "Application/Game/NextWandering/World/Atmosphere.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiTheme.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Modules/NextUI/NextUIModule.hpp"
#include "Modules/NextUI/UiSystem.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Assets/GPU/UniformBuffer.hpp"
#include "Engine/Assets/Loaders/FProcModel.hpp"
#include "Engine/Rendering/Upscaler/UpscalerTypes.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Config/CVarSystem.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Interface/AgentQueries.hpp"
#include "Engine/Runtime/Profiling/ProfilerMacros.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Runtime/Subsystems/NextAudio.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Modules/DevTools/UiDevPanels.hpp"
#include "Modules/ScadLoader/ScadModule.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fmt/format.h>
#include <limits>
#include <optional>
#include <utility>
#include <SDL3/SDL.h>

std::unique_ptr<NextGameInstanceBase> CreateGameInstance(Vulkan::WindowConfig& config,
                                                         Runtime::Config::Options& options, NextEngine* engine)
{
    Modules::Scad::Register();
    NextWandering::RegisterVehicleAoPass();
    if (!NextWandering::northSample) NextWandering::RegisterShotPlasmaPass();
    NextWandering::RegisterSnowfallPass();
    return std::make_unique<NextWanderingGameInstance>(config, options, engine);
}

namespace
{
    // Lead CN171 in snowline_menu.scad, in engine Y-up coordinates.
    constexpr glm::vec3 menuTruck(-1.2f, 0.f, 1.25f);
    constexpr const char* kConfigPath = NextWandering::northSample ?
        "assets/configs/frostline/north.json" : "assets/configs/nextwandering/gameplay.json";
    // Load / unload only with the truck (nearly) stopped inside the site ring.
    constexpr float kHaulMaxSpeedMs = 2.0f;

    // `latitudeDeg` / `longitudeDeg` is the point of the globe that faces the node's local +Y.
    void ConfigureEarthSurface(Assets::Node& node, std::vector<Assets::Model>& models,
                               std::vector<Assets::FMaterial>& materials, float latitudeDeg, float longitudeDeg,
                               const glm::vec3& albedoGain)
    {
        constexpr const char* earthAlbedo = "assets/textures/nextwandering_earth.jpg";
        auto* render = node.GetComponent<Runtime::RenderComponent>();
        if (!render || render->GetModelId() >= models.size() ||
            !Utilities::FileHelper::IsAssetAvailable(earthAlbedo))
        {
            return;
        }

        const float radius = models[render->GetModelId()].GetLocalAABBMax().y;
        const uint32_t texture = Assets::GlobalTexturePool::LoadTexture(earthAlbedo, /*srgb=*/true);

        // Derive an in-memory ocean/ice/land MRA texture directly from the satellite Blue Marble pixels
        // (zero disk asset modification): oceans get crisp ~0.21 specular roughness, ice ~0.65, land ~0.86.
        int32_t mraTextureId = -1;
        if (auto* pool = Assets::GlobalTexturePool::GetInstance())
        {
            if (auto* decoder = Assets::GlobalTexturePool::GetDecodeProvider())
            {
                std::vector<uint8_t> rawBytes;
                Assets::FDecodedLdrTexture decoded{};
                auto* pkg = Utilities::Package::FPackageFileSystem::TryGetInstance();
                if (pkg && pkg->LoadFile(earthAlbedo, rawBytes) && !rawBytes.empty() &&
                    decoder->DecodeLdrTexture(earthAlbedo, "image/jpeg", rawBytes.data(), rawBytes.size(),
                                              /*srgb=*/false, /*supportsBCTextures=*/false, decoded) &&
                    decoded.Width > 0 && decoded.Height > 0 &&
                    decoded.Pixels.size() >= static_cast<size_t>(decoded.Width) * static_cast<size_t>(decoded.Height) * 4u)
                {
                    const int32_t width = decoded.Width;
                    const int32_t height = decoded.Height;
                    const size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
                    std::vector<float> roughField(pixelCount, 0.86f);
                    for (size_t i = 0; i < pixelCount; ++i)
                    {
                        const float r = decoded.Pixels[i * 4u + 0u] / 255.0f;
                        const float g = decoded.Pixels[i * 4u + 1u] / 255.0f;
                        const float b = decoded.Pixels[i * 4u + 2u] / 255.0f;
                        const float luma = (r + g + b) / 3.0f;
                        const float chromaSpan = std::max({r, g, b}) - std::min({r, g, b});
                        const float blueLead = b - std::max(r, g * 0.96f);
                        const float darkWater = (1.0f - glm::smoothstep(0.04f, 0.14f, luma)) *
                            glm::smoothstep(0.004f, 0.03f, b - r);
                        const float oceanMask = std::clamp(
                            std::max(glm::smoothstep(0.045f, 0.14f, blueLead) * (1.0f - glm::smoothstep(0.36f, 0.54f, luma)),
                                     darkWater),
                            0.0f, 1.0f);
                        const float iceMask = glm::smoothstep(0.58f, 0.78f, luma) *
                            (1.0f - glm::smoothstep(0.08f, 0.20f, chromaSpan));
                        float roughness = glm::mix(0.86f, 0.28f, oceanMask);
                        roughness = glm::mix(roughness, 0.65f, iceMask);
                        roughField[i] = roughness;
                    }
                    // Smooth out JPEG 8x8 block boundaries in the derived roughness field via separable box blur.
                    std::vector<float> blurTemp(pixelCount, 0.86f);
                    for (int32_t y = 0; y < height; ++y)
                    {
                        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(width);
                        for (int32_t x = 0; x < width; ++x)
                        {
                            float sum = 0.0f;
                            for (int32_t dx = -3; dx <= 3; ++dx)
                            {
                                const int32_t sx = (x + dx + width) % width;
                                sum += roughField[row + static_cast<size_t>(sx)];
                            }
                            blurTemp[row + static_cast<size_t>(x)] = sum / 7.0f;
                        }
                    }
                    std::vector<uint8_t> mraPixels(pixelCount * 4u);
                    for (int32_t y = 0; y < height; ++y)
                    {
                        for (int32_t x = 0; x < width; ++x)
                        {
                            float sum = 0.0f;
                            for (int32_t dy = -3; dy <= 3; ++dy)
                            {
                                const int32_t sy = std::clamp(y + dy, 0, height - 1);
                                sum += blurTemp[static_cast<size_t>(sy) * static_cast<size_t>(width) + static_cast<size_t>(x)];
                            }
                            const float roughness = sum / 7.0f;
                            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4u;
                            mraPixels[idx + 0u] = 255u;
                            mraPixels[idx + 1u] = static_cast<uint8_t>(std::clamp(roughness * 255.0f, 0.0f, 255.0f));
                            mraPixels[idx + 2u] = 0u;
                            mraPixels[idx + 3u] = 255u;
                        }
                    }
                    mraTextureId = static_cast<int32_t>(pool->RequestNewRawTextureAsync(
                        "nw_earth_ocean_mra", static_cast<uint32_t>(decoded.Width),
                        static_cast<uint32_t>(decoded.Height), /*srgb=*/false,
                        mraPixels.data(), mraPixels.size()));
                }
            }
        }

        render->SetModelId(static_cast<uint32_t>(models.size()));
        models.push_back(Assets::FProcModel::CreateSphere(glm::vec3(0.0f), radius, 192, 96));
        auto materialSlots = render->GetMaterials();
        materialSlots[0] = static_cast<uint32_t>(materials.size());
        Assets::Material earthMat = Assets::Material::Mixture(albedoGain, 1.0f, static_cast<int32_t>(texture));
        earthMat.MRATextureId = mraTextureId;
        earthMat.Metalness = 0.0f;
        earthMat.RefractionIndex = 1.48f;
        earthMat.RefractionIndex2 = 1.48f;
        materials.push_back({earthMat, "Earth Blue Marble"});
        render->SetMaterials(materialSlots);

        const float longitude = glm::radians(longitudeDeg);
        const float latitude = glm::radians(latitudeDeg);
        const glm::vec3 radial(std::sin(longitude) * std::cos(latitude), std::sin(latitude),
                               std::cos(longitude) * std::cos(latitude));
        const glm::vec3 east(std::cos(longitude), 0.0f, -std::sin(longitude));
        const glm::mat3 globeAxes(east, radial, glm::cross(east, radial));
        node.SetRotation(node.Rotation() * glm::quat_cast(glm::transpose(globeAxes)));
    }

    void EnhancePolarSnowMaterials(std::vector<Assets::FMaterial>& materials)
    {
        for (Assets::FMaterial& entry : materials)
        {
            Assets::Material& m = entry.gpuMaterial_;
            if (m.MaterialModel == Assets::Material::Enum::DiffuseLight ||
                m.MaterialModel == Assets::Material::Enum::Dielectric ||
                m.MaterialModel == Assets::Material::Enum::Metallic ||
                m.HasMountainSnow() || m.HasBiomeBlend() || m.HasPaintDecal())
            {
                continue;
            }
            // These prints carry their own roughness, Fresnel response and relief.
            if (entry.name_ == "Earth Blue Marble" || entry.name_ == "terrain_ice" ||
                entry.name_ == "terrain_water" || entry.name_ == "terrain_ice_bed" ||
                entry.name_ == "terrain_moraine" || entry.name_ == "terrain_road_snow" ||
                entry.name_ == "terrain_haul_yard")
            {
                continue;
            }
            std::string lower = entry.name_;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const bool namedSnow = lower.find("snow") != std::string::npos ||
                                   lower.find("ice") != std::string::npos ||
                                   lower.find("frost") != std::string::npos ||
                                   lower.find("terrain") != std::string::npos;
            const glm::vec3 c(m.Diffuse);
            const bool brightNeutralCold =
                c.r > 0.62f && c.g > 0.64f && c.b > 0.66f &&
                c.b >= c.r * 0.96f && m.Metalness < 0.08f && m.Fuzziness >= 0.70f;
            if (!namedSnow && !brightNeutralCold)
            {
                continue;
            }
            m.MaterialModel = Assets::Material::Enum::Mixture;
            m.Metalness = 0.0f;
            m.Fuzziness = std::clamp(m.Fuzziness, 0.72f, 0.92f);
            m.RefractionIndex = 1.31f;
            m.RefractionIndex2 = 1.31f;
            // Negative Reserved2 enables cold glacial cyan subsurface wrap + near-field micro-crystal glint in BSDF.slang.
            m.Reserved2 = -0.35f;
            m.Reserved3 = std::max(m.Reserved3, 0.24f);
        }
    }

    bool IsDynamicBakeRoot(const Assets::Node& node)
    {
        const auto& name = node.GetName();
        return node.GetMetadata().find("anim_") != std::string::npos ||
               name == "we_veh_transport" || name == "fr_carrier" || name == "nw_semi" ||
               name == "we_part_portal_gate" || name == "we_part_plume" || name == "nw_cargo" ||
               name == "nw_lifting_block" || name == "nw_case_straps" || name == "nw_field_case" ||
               name == "nw_falling_ore" || name.starts_with("we_weather_");
    }

    // Exclude the whole assembly before the initial voxel snapshot and disk cache lookup.
    // Raster shading still samples the static probes and GTAO at the current pose.
    void ExcludeFromBake(Assets::Node& node)
    {
        if (auto* render = node.GetComponent<Runtime::RenderComponent>())
        {
            render->SetReceiveGI(false);
        }
        for (const auto& child : node.Children())
        {
            if (child) ExcludeFromBake(*child);
        }
    }

    bool IsNoCollisionModule(const std::string& name)
    {
        return name.starts_with("we_weather_") || name == "we_rescue_marker" || name.starts_with("we_scout_") || name == "we_light_body" || name.starts_with("we_service_") ||
               name == "nw_work_apron" || name == "nw_parking_lines" || name == "nw_motor_pool" || name == "we_aux_lamps" || name == "we_aux_guard" ||
               name == "we_aux_rack" || name == "nw_semi" || name == "nw_semi_wheel" || name == "nw_legs" || name == "we_part_saddle" ||
               name == "we_veh_transport" || name == "we_part_chassis" || name == "we_part_flint_core" ||
               name == "we_part_ice_studs" || name == "we_part_snow_lugs" ||
               name == "we_part_bed_frame" || name == "we_part_wheel" || name == "we_part_plume" || name == "we_mega_engine" ||
               name == "we_mega_engine_far" || name == "we_mega_bwe" || name == "we_mega_nozzle" ||
               name == "we_sky_jupiter" || name == "we_sky_station" || name == "we_sky_cloud_ring" ||
               name == "we_sky_nozzle_clouds" ||
               name == "we_sky_earth_arc" || name == "we_sky_earth_clouds" || name == "we_sky_earth_limb" ||
               name == "we_sky_sun" || name == "we_sky_stars" || name == "we_sky_station_hero" ||
               name == "we_far_ice_horizon" || name == "we_far_mountain" || name == "we_mega_engine_city" ||
               name == "we_mega_engine_facade" || name == "we_part_ore_load" || name == "nw_cargo" ||
               name == "nw_site";
    }

    // Distance along a ray to a box (centre, rotation, half extents). A ray that starts inside the box
    // ignores it, so a probe from a body pressed against a truck is not swallowed by the truck's box.
    std::optional<float> RayBoxDistance(const glm::vec3& origin, const glm::vec3& direction, const glm::vec3& centre,
                                        const glm::quat& rotation, const glm::vec3& half)
    {
        const glm::quat toLocal = glm::inverse(rotation);
        const glm::vec3 o = toLocal * (origin - centre);
        const glm::vec3 d = toLocal * direction;
        float tNear = -std::numeric_limits<float>::max();
        float tFar = std::numeric_limits<float>::max();
        for (int axis = 0; axis < 3; ++axis)
        {
            if (std::abs(d[axis]) < 1.0e-6f)
            {
                if (std::abs(o[axis]) > half[axis])
                {
                    return std::nullopt;
                }
                continue;
            }
            float t0 = (-half[axis] - o[axis]) / d[axis];
            float t1 = (half[axis] - o[axis]) / d[axis];
            if (t0 > t1)
            {
                std::swap(t0, t1);
            }
            tNear = std::max(tNear, t0);
            tFar = std::min(tFar, t1);
            if (tNear > tFar)
            {
                return std::nullopt;
            }
        }
        return tNear > 0.0f ? std::optional<float>(tNear) : std::nullopt;
    }

    // Layers seen from tens to hundreds of km whose detail is many tiny, far-apart pieces (star
    // points, the Milky Way band, engine light dots and jets on the Earth). Automatic mesh LODs are
    // built against the whole model's extent and simply erase such pieces at distance.
    bool IsDeepSpaceLayer(const std::string& name)
    {
        return name == "we_sky_stars" || name == "we_sky_earth_arc" || name == "we_sky_earth_clouds" ||
               name == "we_sky_earth_limb" || name == "we_sky_sun";
    }

    bool HasVisibleMesh(const Assets::Node& node)
    {
        if (const auto* render = node.GetComponent<Runtime::RenderComponent>(); render && render->GetVisible())
        {
            return true;
        }
        for (const auto& child : node.Children())
        {
            if (child && HasVisibleMesh(*child))
            {
                return true;
            }
        }
        return false;
    }

    void DisableModelLodsRecursive(const Assets::Node& node, std::vector<Assets::Model>& models)
    {
        if (const auto render = node.GetComponent<Runtime::RenderComponent>())
        {
            const uint32_t modelIndex = render->GetModelId();
            if (modelIndex < models.size())
            {
                models[modelIndex].SetGenerateLods(false);
            }
        }
        for (const auto& child : node.Children())
        {
            if (child)
            {
                DisableModelLodsRecursive(*child, models);
            }
        }
    }
}

NextWanderingGameInstance::NextWanderingGameInstance(Vulkan::WindowConfig& config,
                                                     Runtime::Config::Options& options, NextEngine* engine)
    : NextGameInstanceBase(config, options, engine)
{
    config.Title = "SNOWLINE FREIGHT  |  雪地运输";
#if IOS
    options.Fullscreen = true;
    config.Resizable = false;
    config.MaxDrawableHeight = 1080;
#else
    config.Width = 1280;
    config.Height = 720;
#endif
    config.ForceSDR = false;
    config.HideTitleBar = false;
}

void NextWanderingGameInstance::ConfigureCVars(NextCVar::FCVarSystem& cvars)
{
    std::string error;
    using Rendering::Upscaler::EUpscalerType;
    auto defaultRenderer = Vulkan::ERT_PathTracing;
    auto defaultUpscaler = EUpscalerType::DLSSRayReconstruction;
#if IOS || ANDROID
    defaultRenderer = Vulkan::ERT_SoftwareModern;
    defaultUpscaler = EUpscalerType::NativeTAAU;
    cvars.SetDefaultFromString("r.taau.lowQuality", "true", &error);
    cvars.SetDefaultFromString("r.bloom.lowQuality", "true", &error);
    cvars.SetDefaultFromString("r.dof.lowQuality", "true", &error);
    cvars.SetDefaultFromString("r.shadow.lowQuality", "true", &error);
    cvars.SetDefaultFromString("r.atmosphere.lowQuality", "true", &error);
#elif defined(__APPLE__)
    defaultUpscaler = EUpscalerType::NativeTAAU;
#endif
    cvars.SetDefaultFromString("r.rendererType", std::to_string(static_cast<int32_t>(defaultRenderer)), &error);
    cvars.SetDefaultFromString("r.upscaler.type", std::to_string(static_cast<int32_t>(defaultUpscaler)), &error);
    cvars.SetDefaultFromString("r.upscaler.qualityMode", "1", &error);
    // One path per pixel: Ray Reconstruction denoises it fully, and the path tracer is the whole
    // frame cost (r.samples 2 cost ~7 ms more on an RTX 4070 while driving). Pixels whose history
    // was just disoccluded still get twice that, not the engine's 4x (another ~5 ms while driving).
    // The graphics settings menu changes both; see NextWandering.md.
    cvars.SetDefaultFromString("r.samples", "1", &error);
    cvars.SetDefaultFromString("r.lowHistorySampleScale", "2", &error);
    // The haul maps and isolated workshop sit outside the fixed grids around world origin.
    cvars.SetDefaultFromString("sys.ambientCubeFollow", "true", &error);

    // The pull-out ends ~165 km from the Earth with the sun and star shell up to ~880 km away;
    // reverse-Z float depth keeps that range precise.
    cvars.SetDefaultFromString("r.camera.farPlane", "2000000", &error);
    cvars.SetDefaultFromString("r.bloom", "true", &error);
    cvars.SetDefaultFromString("r.bloom.intensity", "0.26", &error);
    cvars.SetDefaultFromString("r.bloom.threshold", "1.05", &error);
    cvars.SetDefaultFromString("r.bloom.anamorphicIntensity", "0.14", &error);
    cvars.SetDefaultFromString("r.exposure.auto", "true", &error);
    cvars.SetDefaultFromString("r.exposure.target", "0.18", &error);
    cvars.SetDefaultFromString("r.exposure.speedToLight", "3.6", &error);
    cvars.SetDefaultFromString("r.exposure.speedToDark", "1.1", &error);
    cvars.SetDefaultFromString("r.atmosphere.volumetricShadow", "true", &error);
    cvars.SetDefaultFromString("r.tonemap.operator", "1", &error);
    cvars.SetDefaultFromString("r.post.vignette", "0.28", &error);
    cvars.SetDefaultFromString("r.post.halation", "0.06", &error);
    cvars.SetDefaultFromString("r.post.chromaticAberration", "0.45", &error);
    cvars.SetDefaultFromString("r.post.filmGrain", "0.028", &error);
    cvars.SetDefaultFromString("r.post.sharpen", "0.35", &error);
    cvars.SetDefaultFromString("r.post.lensDirt", "0.45", &error);
    cvars.SetDefaultFromString("r.post.dither", "true", &error);
    cvars.SetDefaultFromString("r.dof.enable", "true", &error);
    cvars.SetDefaultFromString("r.dof.anamorphicSqueeze", "1.8", &error);
    cvars.SetDefaultFromString("r.motionBlur", "true", &error);
    cvars.SetDefaultFromString("r.motionBlur.shutterMs", "20.8", &error);
    cvars.SetDefaultFromString("r.motionBlur.maxPixels", "96", &error);

    cvars.RegisterFloat("nw.shotTime", -1.0f, &forcedShotTime_, NextCVar::ECVarFlags::None,
                        "Lock long-take timeline to a fixed second (< 0 resumes normal clock)",
                        [this]() { shotClock_.SetForcedTime(forcedShotTime_); }, -1.0, 120.0);
    cvars.RegisterBool("nw.classicFleet", false, &classicFleet_, NextCVar::ECVarFlags::None, "Start new north shifts with the original convoy");
    cvars.RegisterBool("nw.driveAudio", true, &driveAudio_, NextCVar::ECVarFlags::None,
                       "Play transporter, snow, winch and delivery sounds");
    cvars.RegisterBool("nw.letterbox", true, &letterboxEnabled_, NextCVar::ECVarFlags::None,
                       "Display 2.39:1 cinema letterbox bars in Shot mode");
    cvars.RegisterBool("nw.plumeLockToShot", false, &plumeLockToShot_, NextCVar::ECVarFlags::None,
                       "Lock plasma plume pulsation clock to shotTime for deterministic captures",
                       [this]() { shotClock_.SetDecorLockToShot(plumeLockToShot_); });
    cvars.RegisterBool("nw.volumetricClouds", true, &volumetricClouds_, NextCVar::ECVarFlags::None,
                       "Render the engine and Earth clouds as local volumes");
    cvars.RegisterBool("nw.snow", true, &snowEnabled_, NextCVar::ECVarFlags::None,
                       "Render windblown snow in the ground-level views");
    cvars.RegisterBool("nw.wheelSpray", true, &wheelSprayEnabled_, NextCVar::ECVarFlags::None,
                       "Render 8-wheel snow rooster-tail spray plumes behind active moving transporters");
    cvars.RegisterBool("nw.wheelTrackGeometry", true, &wheelTrackGeometry_, NextCVar::ECVarFlags::None,
                       "Render nearby snow and mud ridges over the world-space wheel marks");
    cvars.RegisterFloat("nw.vehicleAo", 1.0f, &vehicleAoStrength_, NextCVar::ECVarFlags::None,
                        "Scale analytical underbody ground occlusion for vehicles under SoftwareModern / raster (0=off)",
                        nullptr, 0.0, 2.0);
    cvars.RegisterBool("nw.cinemaGrade", true, &cinemaGrade_, NextCVar::ECVarFlags::None,
                       "Apply stage-driven ASC CDL and split-toning film color grading");
    cvars.RegisterBool("nw.autoFocus", true, &autoFocus_, NextCVar::ECVarFlags::None,
                       "Drive cinema focus distance and anamorphic DoF aperture per shot stage and gameplay camera");
    cvars.RegisterFloat("nw.cameraShake", 1.0f, &cameraShake_, NextCVar::ECVarFlags::None,
                        "Scale deterministic shot airflow/ignition micro-shake and cab head spring inertia (0=rigid)",
                        nullptr, 0.0, 2.0);
    cvars.RegisterBool("nw.runtimeLights", true, &runtimeLightsEnabled_, NextCVar::ECVarFlags::None,
                       "Attach runtime dynamic truck headlights, light masts, nozzle ignition key light and headlight cones");
    cvars.RegisterBool("nw.lock24fps", true, &lock24fps_, NextCVar::ECVarFlags::None,
                       "Lock Shot playback to 24 fps cinema cadence (off runs unlocked with 180-deg equivalent shutter)");
    cvars.RegisterBool("nw.infiniteFuel", false, &infiniteFuel_, NextCVar::ECVarFlags::None,
                       "Disable diesel consumption while driving the 8x8 transporter");
    cvars.RegisterBool("nw.debugHud", false, &debugHud_, NextCVar::ECVarFlags::None,
                       "Show the development overlay (mode, beat, shot time) over the player UI");
    const bool defaultDevPanel = !GetEngine().GetOptions().AgentValidation;
    devPanelEnabled_ = defaultDevPanel;
    devPerfPanel_.SetVisible(defaultDevPanel);
    cvars.RegisterBool("nw.devPanel", defaultDevPanel, &devPanelEnabled_, NextCVar::ECVarFlags::None,
                       "Show the always-on top developer performance & memory telemetry bar",
                       [this]() { devPerfPanel_.SetVisible(devPanelEnabled_); });
    cvars.RegisterBool("nw.devPanelExpanded", false, &devPanelExpanded_, NextCVar::ECVarFlags::None,
                       "Expand the detailed performance & categorized memory breakdown drawer (F5)",
                       [this]()
                       {
                           devPerfPanel_.SetExpanded(devPanelExpanded_);
                           UpdateDriveMouseMode();
                       });
    cvars.RegisterBool("nw.music", true, &musicEnabled_, NextCVar::ECVarFlags::None,
                       "Background music while driving and on story beats (soundscape.json)");
    cvars.RegisterBool("nw.ambience", true, &ambienceEnabled_, NextCVar::ECVarFlags::None,
                       "Polar wind, station and ice ambience around the player (soundscape.json)");
    cvars.RegisterFloat("nw.musicVolume", 1.0f, &musicVolume_, NextCVar::ECVarFlags::None,
                        "Scale the background music and stings", nullptr, 0.0, 2.0);
    cvars.RegisterFloat("nw.ambienceVolume", 1.0f, &ambienceVolume_, NextCVar::ECVarFlags::None,
                        "Scale the ambience beds and spot sounds", nullptr, 0.0, 2.0);
    if constexpr (NextWandering::northSample) return;
    // Only records the request: moving the truck mid-cvar-write would race the physics tick.
    cvars.RegisterString("nw.debugWarp", "", &debugWarp_, NextCVar::ECVarFlags::None,
                         "Debug: warp the truck (Drive) or the suit (Foot) to a haul site id; from the film, "
                         "frame the site with the free camera; '#x,y,z>tx,ty,tz' (SCAD) places the free camera",
                         [this]()
                         {
                             pendingWarp_ = debugWarp_;
                             hasPendingWarp_ = !debugWarp_.empty();
                         });
    if (GetEngine().GetOptions().AgentValidation)
    {
        cvars.RegisterString("nw.testPad", "", &testPad_, NextCVar::ECVarFlags::None, "SDL button name, rt, lt or idle for controller validation");
        cvars.RegisterBool("nw.testFocusLost", false, &testFocusLost_, NextCVar::ECVarFlags::None, "Simulate loss of focus");
        cvars.RegisterBool("nw.testSaveError", false, &testSaveError_, NextCVar::ECVarFlags::None, "Simulate a failed checkpoint");
        cvars.RegisterBool("nw.seedReadTest", false, &seedReadTest_, NextCVar::ECVarFlags::None,
                           "Seed a partial bridge checkpoint for an isolated read validation");
        cvars.RegisterString("nw.testTrack", "", &testTrack_, NextCVar::ECVarFlags::None,
                             "Track an active contract by id, as the map console would",
                             [this]() { if (sceneReady_) TrackContractFromMap(testTrack_); });
        cvars.RegisterString("nw.testComplete", "", &testComplete_, NextCVar::ECVarFlags::None,
                             "Finish an active contract at once, as if every task were delivered (tests skip to a later chapter)",
                             [this]()
                             {
                                 if (!sceneReady_ || testComplete_.empty()) return;
                                 NextWandering::FHaulBook& book = haul_.Book();
                                 const int previous = book.Tracked();
                                 const bool wasComplete = book.ShiftComplete();
                                 const NextWandering::FHaulResult res = book.CompleteForTest(testComplete_);
                                 PushToast(res.Message);
                                 if (!res.Ok) return;
                                 if (workLive_) saveDirty_ = true;
                                 AnnounceHaul(res, ActiveTruck(), previous, wasComplete);
                             });
    }
    // Validation runs start from defaults; the film would hold every new-shift script for a minute.
    cvars.RegisterBool("nw.prologue", !GetEngine().GetOptions().AgentValidation, &prologueEnabled_, NextCVar::ECVarFlags::None,
                       "Play the north story's opening film when a new expedition shift starts");
    cvars.RegisterString("nw.take", "", &takeId_, NextCVar::ECVarFlags::None,
                         "Select a long take: surface (the engine and the station) or antarctic (the polar "
                         "shaft and the engine array). Leave unset at startup to show the map selection.",
                         [this]() { takeRequested_ = true; });
    cvars.RegisterString("nw.suitColor", "red", &suitColor_, NextCVar::ECVarFlags::None,
                         "On-foot suit fabric: red (default, reads against the snow) or white",
                         [this]() { suitPlayer_.SetSuitColor(suitColor_); });
}

void NextWanderingGameInstance::RegisterAgentQueries(Runtime::Agent::FAgentQueryRegistry& reg)
{
    reg.Add("mode", [this]() -> std::string { return ModeName(); });
    reg.Add("devPanelVisible", [this]() { return devPerfPanel_.IsVisible(); });
    reg.Add("devPanelExpanded", [this]() { return devPerfPanel_.IsExpanded(); });
    reg.Add("processPrivateMB", [this]() { return static_cast<double>(devPerfPanel_.LastProcessPrivateBytes()) / (1024.0 * 1024.0); });
    reg.Add("processWorkingSetMB", [this]() { return static_cast<double>(devPerfPanel_.LastProcessWorkingSetBytes()) / (1024.0 * 1024.0); });
    reg.Add("trackedRamMB", [this]() { return static_cast<double>(devPerfPanel_.LastTrackedRamBytes()) / (1024.0 * 1024.0); });
    reg.Add("take", [this]() -> std::string
    {
        return (loadingTake_ || sceneReady_) ? config_.TakeId() : std::string{};
    });
    // The scaled Earth layer is up (after the ground/Earth swap of the active take).
    reg.Add("earthLayer", [this]() { return (lastStageMask_ & 4u) != 0u && lastStageMask_ != 0xFFFFFFFFu; });
    reg.Add("shotTime", [this]() { return static_cast<double>(shotClock_.ShotTime()); });
    reg.Add("snowIntensity", [this]() { return static_cast<double>(snowfall_.Strength); });
    reg.Add("snowLoad", [this]() { return static_cast<double>(wheelTracks_.SnowLoad()); });
    reg.Add("wheelTrackTiles", [this]() { return static_cast<double>(wheelTracks_.TileCount()); });
    reg.Add("wheelTrackStrokes", [this]() { return static_cast<double>(wheelTracks_.StrokeCount()); });
    reg.Add("wheelTrackReusedStrokes", [this]() { return static_cast<double>(wheelTracks_.ReusedStrokeCount()); });
    reg.Add("wheelTrackRidges", [this]() { return static_cast<double>(wheelTracks_.VisibleRidges()); });
    reg.Add("wheelTrackCutRidges", [this]() { return static_cast<double>(wheelTracks_.CutRidgeCount()); });
    reg.Add("wheelTrackRidgeTotal", [this]() { return static_cast<double>(wheelTracks_.RidgeCount()); });
    reg.Add("wheelTrackLinkedRidges", [this]() { return static_cast<double>(wheelTracks_.LinkedRidgeCount()); });
    reg.Add("wheelTrackTrails", [this]() { return static_cast<double>(wheelTracks_.TrailCount()); });
    reg.Add("wheelTrackTrailRidges", [this]() { return static_cast<double>(wheelTracks_.TrailRidgeCount()); });
    // Visible ground under most of the driven truck's touching wheels (GroundFinish.hpp codes).
    reg.Add("wheelFinish", [this]() -> std::string
    {
        std::array<int, static_cast<size_t>(NextWandering::EGroundFinish::Count)> votes{};
        const auto& contacts = vehicle_.Telemetry().wheelGround;
        for (size_t i = 0; vehicle_.IsActive() && i < contacts.size() && i < vehicle_.WheelSurfaces().size(); ++i)
        {
            ++votes[static_cast<size_t>(wheelTracks_.FinishUnder(contacts[i], vehicle_.WheelSurfaces()[i]))];
        }
        votes[0] = 0;
        const auto best = std::max_element(votes.begin(), votes.end());
        return *best > 0 ? NextWandering::GroundFinishFx(static_cast<NextWandering::EGroundFinish>(best - votes.begin())).Code
                         : "none";
    });
    // Spray look thrown by most wheels last frame: none, powder, deep_snow, mud, dust, road_mist, frost.
    reg.Add("sprayLook", [this]() -> std::string
    {
        static constexpr std::array<const char*, 7> names{"none", "powder", "deep_snow", "mud", "dust", "road_mist", "frost"};
        std::array<int, names.size()> votes{};
        for (const auto look : sprayLooks_)
        {
            ++votes[std::min(static_cast<size_t>(look), names.size() - 1)];
        }
        votes[0] = 0;
        const auto best = std::max_element(votes.begin(), votes.end());
        return *best > 0 ? names[best - votes.begin()] : "none";
    });
    reg.Add("fogDensity", [this]()
    {
        return (sceneReady_ || menuLive_) ? static_cast<double>(NextWandering::FHeightFog::Read(GetEngine().GetScene().GetEnvSettings()).Density) : 0.0;
    });
    reg.Add("beat", [this]() { return static_cast<int64_t>(shotClock_.CurrentBeat()); });
    reg.Add("pauseOpen", [this]() { return break_ != EBreak::None; });
    reg.Add("rescueOpen", [this]() { return break_ == EBreak::Rescue; });
    reg.Add("saveErrorOpen", [this]() { return break_ == EBreak::SaveError; });
    reg.Add("physicsPaused", [this]() { auto* p = GetEngine().GetPhysicsEngine(); return p && p->IsPaused(); });
    reg.Add("pauseStable", [this]()
    {
        auto* physics = GetEngine().GetPhysicsEngine();
        return break_ != EBreak::None && physics && physics->GetBodyStats().simulatedSteps == breakSteps_ &&
               vehicle_.FuelLiters() == breakFuel_ && glm::distance(vehicle_.BodyPosition(), breakPosition_) < 0.001f;
    });
    reg.Add("inputHeld", [this]() { return keyForward_ || keyWinchReel_ || keySpace_ || keyBack_; });
    reg.Add("paused", [this]() { return shotClock_.IsPaused(); });
    // Cinema timeline + key hints are up (paused, or input in the last 3 s).
    reg.Add("cinemaUi", [this]() { return CinemaUiVisible(); });
    reg.Add("shotMusicPlaying", [this]()
    {
        NextAudio* audio = GetEngine().GetAudio();
        return audio && !shotMusicPath_.empty() && audio->IsSoundPlaying(shotMusicPath_);
    });
    reg.Add("consoleOpen", []() { return DevTools::FUiDevPanels::Get().IsConsoleOpen(); });
    // Soundscape: the music mood and track playing (empty in silence), a sting, the ambience beds.
    reg.Add("musicMood", [this]() -> std::string { return soundscape_.Mood(); });
    reg.Add("musicTrack", [this]() -> std::string { return soundscape_.Track(); });
    reg.Add("stingPlaying", [this]() { return soundscape_.StingPlaying(); });
    reg.Add("ambienceBeds", [this]() { return static_cast<int64_t>(soundscape_.AudibleBeds()); });
    reg.Add("ambienceLevel", [this]() { return static_cast<double>(soundscape_.AmbienceLevel()); });
    reg.Add("soundContext", [this]() -> std::string
    {
        static constexpr std::array<const char*, static_cast<size_t>(NextWandering::ESoundContext::Count)> names{
            "off", "field", "map", "film", "garage", "review", "menu"};
        return names[static_cast<size_t>(SoundContext())];
    });
    reg.Add("review", [this]() -> std::string
            {
                return review_.Playing() ? "flight" : review_.Open() ? "report" : "ground";
            });
    reg.Add("reviewTime", [this]() { return static_cast<double>(review_.Time); });
    reg.Add("hopperVisible", [this]()
            {
                const auto* truck = convoy_.GetTransporter(HaulTruck());
                return truck && truck->OreLoad && HasVisibleMesh(*truck->OreLoad);
            });
    reg.Add("engineBank", [this]() { return driveSound_.Bank; });
    reg.Add("driveSound", [this]()
            {
                auto* audio = GetEngine().GetAudio();
                return audio && std::any_of(drivePaths_.begin(), drivePaths_.end(),
                    [audio](const auto& path) { return !path.empty() && audio->IsSoundPlaying(path); });
            });
    reg.Add("playingCues", [this]()
            {
                std::string cues;
                if (auto* audio = GetEngine().GetAudio())
                {
                    for (size_t i = 0; i < drivePaths_.size(); ++i)
                    {
                        if (!drivePaths_[i].empty() && audio->IsSoundPlaying(drivePaths_[i]))
                        {
                            cues += std::string(NextWandering::FDriveMix::names[i]) + " ";
                        }
                    }
                    if (audio->IsSoundPlaying("local/nextwandering/vehicles/hoist_loop.wav")) cues += "hoist ";
                    if (audio->IsSoundPlaying("local/nextwandering/vehicles/diff.wav")) cues += "diff ";
                    if (audio->IsSoundPlaying("assets/sounds/nextwandering/received.wav"))
                    {
                        cues += "received ";
                    }
                }
                return cues;
            });
    reg.Add("camKeyCount", [this]() { return static_cast<int64_t>(cameraRail_.KeyCount()); });
    reg.Add("camX", [this]() { return static_cast<double>(activeCamera_.Position.x); });
    reg.Add("camY", [this]() { return static_cast<double>(activeCamera_.Position.y); });
    reg.Add("camZ", [this]() { return static_cast<double>(activeCamera_.Position.z); });
    reg.Add("convoyCount", [this]() { return static_cast<int64_t>(convoy_.Count()); });
    for (const std::string phase : {"occupied", "relieved", "crew", "observer"})
    {
        reg.Add(phase, [this, phase]() { return static_cast<int64_t>(haul_.ActiveSceneGroups(phase)); });
    }
    reg.Add("crewRigs", [this]() { return static_cast<int64_t>(suitPlayer_.CrewCount()); });
    reg.Add("motionParts", [this]() { return static_cast<int64_t>(motion_.PartCount()); });
    reg.Add("motionVehicles", [this]() { return static_cast<int64_t>(motion_.VehicleCount()); });
    reg.Add("vehicle0Travel", [this]() { return static_cast<double>(motion_.VehicleTravel(0)); });
    reg.Add("liveRebuilds", [this]() { return static_cast<int64_t>(liveWatcher_.RebuildCount()); });
    reg.Add("cabDoorOpen", [this]()
    {
        if (access_.truck < 0) return false;
        const auto* rig = convoy_.GetTransporter(access_.truck);
        if (!rig) return false;
        const auto& door = rig->CabDoors[access_.side > 0 ? 1 : 0];
        return door && std::abs(door->Rotation().w) < 0.99f;
    });
    reg.Add("footLookOffset", [this]()
    {
        return std::remainder(static_cast<double>(suitPlayer_.CameraYaw() - suitPlayer_.Yaw()) + 3.14159265, 6.2831853);
    });
    reg.Add("handBusy", [this]() { return hand_.action != EHandAction::Idle; });
    reg.Add("nearBay", [this]()
    {
        float gap;
        return mode_ == EMode::Foot && NearbyAccess(true, gap) >= 0;
    });
    reg.Add("nearTransporter", [this]() { return nearTransporterIdx_ >= 0; });
    reg.Add("gearMode", [this]() -> std::string { return vehicle_.Drivetrain().GearCode(); });
    reg.Add("awd", [this]() { return vehicle_.Drivetrain().Awd; });
    reg.Add("groundedWheels", [this]() {
        const auto& contacts = vehicle_.WheelContacts();
        return static_cast<int>(std::count(contacts.begin(), contacts.end(), true));
    });
    reg.Add("bodyTilt", [this]() { return static_cast<double>(std::abs((vehicle_.BodyRotation() * glm::vec3(0,0,1)).y)); });
    reg.Add("diffLock", [this]() { return vehicle_.Drivetrain().DiffLock; });
    reg.Add("surface", [this]() -> std::string { return NextWandering::FSurfaceQuery::SurfaceCode(vehicle_.DominantSurface()); });
    reg.Add("footSink", [this]() { return static_cast<double>(suitPlayer_.VisualSink()); });
    reg.Add("footprints", [this]() { return static_cast<double>(wheelTracks_.FootprintCount()); });
    reg.Add("footGait", [this]() -> std::string { return NextWandering::FSuitPlayer::GaitName(suitPlayer_.Gait()); });
    reg.Add("footSpeed", [this]() { return static_cast<double>(suitPlayer_.Speed()); });
    reg.Add("cabAccess", [this]() -> std::string
    {
        return access_.truck < 0 ? "idle" : access_.boarding ? "boarding" : "exiting";
    });
    reg.Add("footAnim", [this]() -> std::string { return suitPlayer_.AnimName(); });
    reg.Add("footOnGround", [this]() { return suitPlayer_.OnGround(); });
    reg.Add("footJump", [this]() -> std::string { return NextWandering::FSuitPlayer::JumpName(suitPlayer_.Jump()); });
    reg.Add("footSurface", [this]() -> std::string
            { return NextWandering::FSurfaceQuery::SurfaceCode(suitPlayer_.Surface()); });
    reg.Add("cameraArm", [this]() { return static_cast<double>(suitPlayer_.CameraArm()); });
    reg.Add("suitColor", [this]() -> std::string { return suitPlayer_.SuitColorName(); });
    reg.Add("speedKmh", [this]() { return static_cast<double>(vehicle_.SpeedKmh()); });
    reg.Add("fuel", [this]() { return static_cast<double>(vehicle_.FuelLiters()); });
    reg.Add("rutDepth", [this]() { return static_cast<double>(vehicle_.RutDepth()); });
    reg.Add("overturned", [this]() { return vehicle_.Overturned(); });
    reg.Add("support", [this]() { return winch_.HasSupport(); });
    reg.Add("winchPicker", [this]() { return winchPicker_; });
    reg.Add("towTruck", [this]() { return static_cast<int64_t>(towVehicle_.TransporterIndex()); });
    reg.Add("towDrive", [this]() { return driveTogether_; });
    reg.Add("cableLength", [this]() { return static_cast<double>(winch_.CableLength()); });
    reg.Add("followError", [this]() { return static_cast<double>(follow_.MaxError()); });
    reg.Add("frontSteer", [this]() { return static_cast<double>((towHook_ == 0 ? vehicle_ : towVehicle_).CurrentSteer()); });
    reg.Add("rearSteer", [this]() { return static_cast<double>((towHook_ == 0 ? towVehicle_ : vehicle_).CurrentSteer()); });
    reg.Add("towSpeed", [this]() { return static_cast<double>(towVehicle_.SpeedKmh()); });
    reg.Add("winchAttached", [this]() { return winch_.IsAttached(); });
    reg.Add("winchHook", [this]() -> std::string { return winch_.HookName(); });
    reg.Add("winchCandidates", [this]() { return static_cast<int64_t>(winch_.InRangeCandidates().size()); });
    // World Z of the anchor F would hook now (0 with none in range): scripts wait for the right one.
    reg.Add("winchTargetZ", [this]() -> double
            {
                for (const NextWandering::FWinchAnchorCandidate& c : winch_.InRangeCandidates())
                {
                    if (c.IsSelected)
                    {
                        return static_cast<double>(c.WorldPos.z);
                    }
                }
                return 0.0;
            });
    reg.Add("flintIntegrity", [this]()
            { return static_cast<double>(haul_.Book().FragileIntegrity(HaulTruck())); });
    reg.Add("relayDelivered", [this]() { return haul_.Book().IsDone("first_flint"); });
    reg.Add("contractsDone", [this]() { return static_cast<int64_t>(haul_.Book().DoneCount()); });
    reg.Add("requiredDone", [this]() { return static_cast<int64_t>(haul_.Book().RequiredDone()); });
    reg.Add("routeBranch", [this]()
    {
        NextWandering::FHaulHud hud;
        FillHaulHud(hud);
        return hud.Branch;
    });
    reg.Add("routeHint", [this]() -> std::string
            {
                NextWandering::FHaulHud hud;
                FillHaulHud(hud);
                return hud.RouteHint;
            });
    reg.Add("dispatchOpen", [this]() { return northDispatch_; });
    reg.Add("resumed", [this]() { return resumed_; });
    reg.Add("deliveryFilm", [this]() -> std::string {
        return haul_.Reveal == EReveal::Bridge ? "bridge" : haul_.Reveal == EReveal::Ridge ? "ridge" : "off";
    });
    reg.Add("deliveryTime", [this]() { return static_cast<double>(haul_.RevealTime); });
    reg.Add("pendingResult", [this]() { return haul_.Book().ShiftComplete() && !reportSeen_; });
    reg.Add("saveStatus", [this]() -> std::string
            {
                using Status = NextWandering::FShiftStore::EStatus;
                switch (store_.Status)
                {
                case Status::Empty: return "empty";
                case Status::Ready: return "ready";
                case Status::Backup: return "backup";
                case Status::Invalid: return "invalid";
                case Status::Newer: return "newer";
                case Status::Failed: return "failed";
                }
                return "unknown";
            });
    reg.Add("resumeSite", [this]() -> std::string
            { return workLive_ && ActiveTruck() >= 0 ? stations_[ActiveTruck()] : ""; });
    reg.Add("shiftComplete", [this]() { return haul_.Book().ShiftComplete(); });
    reg.Add("contractsTotal", [this]() { return static_cast<int64_t>(haul_.Book().Contracts().size()); });
    reg.Add("completed", [this]() -> std::string
            {
                std::string ids;
                for (const NextWandering::FContractDef& c : haul_.Book().Contracts())
                {
                    if (haul_.Book().IsDone(c.Id))
                    {
                        ids += (ids.empty() ? "" : ",") + c.Id;
                    }
                }
                return ids;
            });
    reg.Add("tracked", [this]() -> std::string
            {
                const int t = haul_.Book().Tracked();
                return t >= 0 ? haul_.Book().Contracts()[static_cast<size_t>(t)].Id : std::string();
            });
    reg.Add("nextStop", [this]() -> std::string
            {
                const auto dest = haul_.Destination(HaulTruck(), PlayerGround());
                if (haul_.Book().IsSemi(dest.Carrier)) return fmt::format("S0{}", 4 + dest.Carrier - haul_.Book().Semi());
                return dest.Carrier >= 0 ? fmt::format("truck:{}", dest.Carrier) : dest.Site;
            });
    reg.Add("relayTruck", [this]() { return static_cast<int64_t>(RelayTruck()); });
    reg.Add("wheels", [this]()
    {
        const auto* rig = convoy_.GetTransporter(ActiveTruck());
        return static_cast<int64_t>(rig ? rig->Wheels.size() : 0);
    });
    reg.Add("chassisAligned", [this]()
    {
        const auto* rig = convoy_.GetTransporter(ActiveTruck());
        return rig && rig->Chassis && glm::distance(rig->Chassis->WorldTranslation(), vehicle_.RenderGroundPosition()) < 0.1f;
    });
    reg.Add("payloadKg", [this]() { return static_cast<double>(vehicle_.PayloadKg()); });
    reg.Add("grossKg", [this]() { return static_cast<double>(vehicle_.MassKg()); });
    reg.Add("loadCenterX", [this]() { return static_cast<double>(vehicle_.LoadCenter().x); });
    reg.Add("semiKg", [this]() { return static_cast<double>(haul_.Book().Payload(haul_.Book().Semi(focus_)).Kg); });
    reg.Add("stock", [this]() { return static_cast<int64_t>(haul_.Book().Stock(HaulTruck())); });
    reg.Add("owned", [this]()
    {
        int64_t count = 0;
        for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
            if (IsFleetTruck(i)) ++count;
        return count;
    });
    reg.Add("activeTruck", [this]() { return static_cast<int64_t>(ActiveTruck()); });
    reg.Add("saddle", [this]() { return haul_.Book().Saddle(ActiveTruck()); });
    reg.Add("coupled", [this]() { return semis_[focus_].Body != invalidNextVehicleId; });
    reg.Add("semiUsed", [this]() { return static_cast<int64_t>(haul_.Book().BayUsedSlots(haul_.Book().Semi(focus_))); });
    reg.Add("pinDistance", [this]() { return static_cast<double>(PinDistance()); });
    reg.Add("snowWear", [this]() { return static_cast<double>(haul_.SnowWear(ActiveTruck())); });
    reg.Add("loadAnimation", [this]() { return haul_.Transferring(); });
    reg.Add("legExtension", [this]() { return static_cast<double>(semis_[focus_].LegExtension); });
    reg.Add("uprightCount", [this]() { return uprightCount_; });
    reg.Add("pinAngle", [this]() { return static_cast<double>(PinAngle()); });
    reg.Add("semiCapacity", [this]() { return static_cast<int64_t>(haul_.Book().Semi() < 0 ? 0 : 4 + focus_); });
    reg.Add("semiX", [this]() { return static_cast<double>(semis_[focus_].Pos.x); });
    reg.Add("semiZ", [this]() { return static_cast<double>(semis_[focus_].Pos.z); });
    reg.Add("semiWheels", [this]() { return static_cast<int64_t>(levelIndex_.Semi[focus_].Wheels.size()); });
    reg.Add("bayCapacity", [this]() { return static_cast<int64_t>(haul_.Book().BayCapacity(HaulTruck())); });
    reg.Add("tireMeshes", [this]() -> int64_t
    {
        const auto* rig = convoy_.GetTransporter(HaulTruck());
        if (!rig) return 0;
        const auto visible = [](const auto& node) { return node && HasVisibleMesh(*node); };
        return std::count_if(rig->IceStuds.begin(), rig->IceStuds.end(), visible) +
               std::count_if(rig->SnowLugs.begin(), rig->SnowLugs.end(), visible);
    });
    reg.Add("departureAdvice", [this]() { return DepartureAdvice(); });
    reg.Add("winchRange", [this]() { return static_cast<double>(winch_.MaxRange()); });
    reg.Add("impactScale", [this]() { return static_cast<double>(vehicle_.Setup().ImpactScale()); });
    reg.Add("beamRange", [this]() { return static_cast<double>(vehicle_.Setup().BeamRange()); });
    reg.Add("heavyEngine", [this]() { return vehicle_.Setup().Heavy; });
    reg.Add("tires", [this]() -> std::string { return vehicle_.Setup().TireId(); });
    reg.Add("flatbed", [this]() { return haul_.Book().Flatbed(HaulTruck()); });
    reg.Add("saddleVisible", [this]()
    {
        const auto* rig = convoy_.GetTransporter(HaulTruck());
        return rig && rig->Saddle && HasVisibleMesh(*rig->Saddle);
    });
    reg.Add("bareFrame", [this]() { return haul_.Book().Setup(HaulTruck()).Bare; });
    reg.Add("garageParts", [this]()
    {
        const auto* rig = convoy_.GetTransporter(HaulTruck());
        int mask = 0;
        if (rig)
            for (const auto& part : rig->Accessories)
                mask = mask * 2 + (part && HasVisibleMesh(*part));
        return static_cast<int64_t>(mask);
    });
    reg.Add("inGarageBay", [this]() { return InGarageBay(ActiveTruck()); });
    reg.Add("garageCount", [this]() { return static_cast<int64_t>(garagePoses_.size()); });
    reg.Add("garageCameraX", [this]() { return static_cast<double>(garageCameraX_); });
    reg.Add("garageFleet", [this]() { return break_ == EBreak::Workshop && garageFleet_; });
    reg.Add("garageTarget", [this]() { return static_cast<int64_t>(garageTarget_); });
    reg.Add("garagePreset", [this]() { return ActiveTruck() >= 0 && ActiveTruck() < static_cast<int>(garagePresets_.size()) && garagePresets_[ActiveTruck()].Saved; });
    reg.Add("garageYaw", [this]() { return static_cast<double>(garageYaw_); });
    reg.Add("workshop", [this]() { return break_ == EBreak::Workshop; });
    reg.Add("frameVisible", [this]()
    {
        const auto* rig = convoy_.GetTransporter(HaulTruck());
        return rig && rig->BedFrame && HasVisibleMesh(*rig->BedFrame);
    });
    reg.Add("bayUsed", [this]() { return static_cast<int64_t>(haul_.Book().BayUsedSlots(HaulTruck())); });
    // Story: the opening film, radio lines played, the brief card, hand cargo in the suit's arms.
    reg.Add("prologue", [this]() { return prologue_.Active; });
    reg.Add("prologueShot", [this]() { return prologue_.Active ? static_cast<int64_t>(prologue_.Shot) : int64_t{-1}; });
    reg.Add("radioPlayed", [this]() { return static_cast<int64_t>(hud_.RadioFeed().Played()); });
    reg.Add("radioPending", [this]() { return static_cast<int64_t>(hud_.RadioFeed().Pending()); });
    reg.Add("briefOpen", [this]() { return briefOpen_; });
    reg.Add("carrying", [this]() -> std::string
    {
        return carrying_ >= 0 ? haul_.Book().Instances()[static_cast<size_t>(carrying_)].Type : std::string{};
    });
    reg.Add("handPending", [this]() { return static_cast<int64_t>(haul_.Book().HandPending(HaulTruck())); });
    reg.Add("footSite", [this]() -> std::string
    {
        const auto* door = mode_ == EMode::Foot ? haul_.FootSiteAt(suitPlayer_.Position()) : nullptr;
        return door ? door->Id : std::string{};
    });
    reg.Add("bayCargo", [this]() -> std::string
            {
                std::string types;
                for (const NextWandering::FBayItem& item : haul_.Book().Bay(HaulTruck()))
                {
                    types += (types.empty() ? "" : ",") + item.Type;
                }
                return types;
            });
    reg.Add("nearSite", [this]() -> std::string
            {
                if (mode_ != EMode::Foot && mode_ != EMode::Drive)
                {
                    return {};
                }
                const NextWandering::FSiteMarker* site = haul_.FreightSite(HaulTruck(), PlayerGround());
                return site ? site->Id : std::string();
            });
    reg.Add("fuelOpen", [this]() -> std::string
            {
                std::string ids;
                for (const NextWandering::FSiteDef& s : haul_.Book().Sites())
                {
                    if (s.Fuel && haul_.Book().IsFuelOpen(s.Id))
                    {
                        ids += (ids.empty() ? "" : ",") + s.Id;
                    }
                }
                return ids;
            });
    reg.Add("rumbleLow", [this]() { return static_cast<double>(rumble_.x); });
    reg.Add("rumbleHigh", [this]() { return static_cast<double>(rumble_.y); });
    reg.Add("padHints", [this]() { return padHints_; });
    reg.Add("mapOpen", [this]() { return orbitalMap_.IsOpen(); });
    // 0 = ground camera, 1 = the camera has arrived over the map.
    reg.Add("mapProgress", [this]() { return static_cast<double>(orbitalMap_.Progress()); });
    reg.Add("mapSettled", [this]() { return orbitalMap_.IsSettled(); });
    reg.Add("controlsOpen", [this]() { return showControls_; });
    // Map console: tab, selection ("site:<id>" / "contract:<id>" / "truck:<n>") and the marker
    // under the cursor; the view centre for drag checks.
    reg.Add("mapTab", [this]() -> std::string { return NextWandering::MapTabName(mapConsole_.Tab); });
    reg.Add("mapSelected", [this]() -> std::string { return mapConsole_.Selected; });
    reg.Add("mapHover", [this]() -> std::string { return mapHover_; });
    reg.Add("mapFocusX", [this]() { return static_cast<double>(orbitalMap_.Focus().x); });
    reg.Add("mapFocusZ", [this]() { return static_cast<double>(orbitalMap_.Focus().z); });
    // The current take's haul area (N-017 / S-1) progress: completed contracts / all contracts, 0..1.
    // n017Progress is the name the first take's scripts use; both read the same value.
    const auto areaProgress = [this]()
    {
        const size_t total = haul_.Book().Contracts().size();
        return total > 0 ? static_cast<double>(haul_.Book().DoneCount()) / static_cast<double>(total) : 0.0;
    };
    reg.Add("areaProgress", areaProgress);
    reg.Add("n017Progress", areaProgress);
    reg.Add("areaCode", [this]() -> std::string { return haul_.Book().Area().Code; });
    reg.Add("groundY", [this]() { return static_cast<double>(PlayerGround().y); });
    reg.Add("graphicsPanel", [this]() { return qualityPanel_.IsOpen() ? 1.0 : 0.0; });
    // Frame and whole-frame GPU time, smoothed over ~0.5 s (the graphics panel's header).
    reg.Add("frameMs", [this]() { return static_cast<double>(qualityPanel_.FrameMs()); });
    reg.Add("gpuMs", [this]() { return static_cast<double>(qualityPanel_.GpuMs()); });
    reg.Add("cameraView", [this]() -> std::string
            { return vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab ? "cab" : "orbit"; });
    reg.Add("driveMouseLook", [this]() { return driveMouseLook_; });
    reg.Add("cameraYawOffset", [this]() { return static_cast<double>(vehicleCamera_.YawOffset()); });
    reg.Add("playerX", [this]()
            { return static_cast<double>(mode_ == EMode::Drive ? vehicle_.BodyPosition().x : suitPlayer_.Position().x); });
    reg.Add("playerZ", [this]()
            { return static_cast<double>(mode_ == EMode::Drive ? vehicle_.BodyPosition().z : suitPlayer_.Position().z); });
}

void NextWanderingGameInstance::OnInit()
{
#if defined(__APPLE__)
    using Rendering::Upscaler::EUpscalerType;
    auto& engine = GetEngine();
    // User settings and command-line overrides load after the platform default.
    if (engine.GetUserSettings().UpscalerType == static_cast<int32_t>(EUpscalerType::DLSSRayReconstruction))
    {
        engine.ApplyUpscalerConfigurationFromSettings();
    }
#endif

    // Release CPU vertex/index copies after Scene::RebuildMeshBuffer uploads GPU buffers and
    // builds CPU BVH + Jolt collision shapes (saves ~1.9 GB on large SCAD levels).
    GOption->KeepCPUMeshData = false;
    {
        const std::string audioPak = Utilities::FileHelper::GetPlatformFilePath("assets/paks/nextwandering-audio.pak");
        std::error_code ec;
        if (std::filesystem::exists(audioPak, ec))
        {
            Utilities::Package::FPackageFileSystem::GetInstance().MountPak(audioPak);
        }
    }
    if constexpr (NextWandering::northSample)
    {
        if (!config_.Load(kConfigPath) || config_.Takes.empty())
        {
            throw std::runtime_error("Missing north sample configuration");
        }
        config_.Takes.front().Music.clear();
        LoadTake(0, {}, true);
        return;
    }
    config_.Load(kConfigPath);
    if (config_.Takes.empty())
    {
        config_.Takes.push_back({.ScenePath = config_.ScenePath, .Shot = config_.Shot, .Bounds = config_.Bounds});
    }

    const std::string& scene = GetEngine().GetOptions().SceneName;
    if (scene.empty() && !takeRequested_)
    {
        if (auto* ui = Modules::NextUI::Get(GetEngine()))
        {
            startupSplash_ = true;
            ui->SetStartupOverlay(&NextWandering::FWanderingHud::DrawStartupSplash);
            // Tool icons are optional: the card credits the tools by name, with an icon where one is supplied.
            static constexpr const char* credits[] = {"codex", "claude-code", "antigravity"};
            if (auto* host = GetEngine().GetUiHost())
            {
                for (int i = 0; i < 3; ++i)
                {
                    const std::string icon = fmt::format("assets/brand/devtools/{}.png", credits[i]);
                    if (!Utilities::FileHelper::IsAssetAvailable(icon)) continue;
                    const auto texture = host->RequestTexture(icon, false, Runtime::EUiTextureLifetime::Persistent);
                    if (texture.valid)
                        NextWandering::FWanderingHud::SetSplashCredit(
                            i, static_cast<ImTextureID>(texture.id), ImVec2(texture.pixelSize.x, texture.pixelSize.y));
                }
            }
        }
        OpenStore();
        LoadMenuScene();
        return;
    }

    // An explicit scene picks its matching take, with nw.take as the fallback for custom scenes.
    const int byScene = config_.FindTakeByScene(scene);
    int take = byScene >= 0 ? byScene : config_.FindTake(takeId_);
    if (take < 0)
    {
        if (!takeId_.empty())
        {
            SPDLOG_WARN("[NextWandering] unknown take '{}'; playing '{}'", takeId_, config_.Takes.front().Id);
        }
        take = 0;
    }
    LoadTake(take, scene);
}

void NextWanderingGameInstance::LoadMenuScene()
{
    qualityPanel_.SetOpen(GetEngine(), false);
    hud_.ResetMenu();
    menuPending_ = true;
    GetEngine().RequestLoadScene({.filename = "assets/scad/source/wandering/snowline_menu.scad"});
}

void NextWanderingGameInstance::BeforeSceneRebuild(std::vector<std::shared_ptr<Assets::Node>>& nodes,
                                                   std::vector<Assets::Model>& models,
                                                   std::vector<Assets::FMaterial>& materials,
                                                   std::vector<Assets::LightObject>& lights,
                                                   std::vector<Assets::AnimationTrack>& tracks)
{
    sceneReady_ = false;
    access_ = {};
    ReleaseWinch();
    for (int i = 0; i < 2; ++i) StopSemi(i);
    vehicle_.Exit(GetEngine().GetPhysicsEngine());
    suitPlayer_.Despawn();
    convoy_.Clear();
    haul_.Clear();
    motion_.Clear();
    plume_.Clear();
    shotPlasma_ = {};
    cameraRail_.Clear();
    cameraHandoff_.Cancel();
    mode_ = EMode::Shot;

    if (menuPending_)
    {
        NextWandering::FRuntimeLights::AddMenuLights(materials, lights, menuTruck);
        suitPlayer_.InjectRigAssets(models, materials);
        EnhancePolarSnowMaterials(materials);
        wheelTracks_.InjectAssets(nodes, models, materials, 512);
        return;
    }

    // Strip the loader's default linear campath track for our long-take path so Scene::Update
    // does not overwrite OverrideRenderCamera with its own wall-clock animation playback.
    const std::string ownedCamNode = "campath_" + config_.Shot.PathName;
    tracks.erase(
        std::remove_if(tracks.begin(), tracks.end(),
                       [&](const Assets::AnimationTrack& tr)
                       { return tr.NodeName_ == ownedCamNode || tr.AnimationName == config_.Shot.PathName; }),
        tracks.end());

    // Inject winter suit character rig & 3D winch steel cable before GPU primitive buffer sizing.
    if (!NextWandering::northSample) suitPlayer_.InjectRigAssets(models, materials);
    winch_.InjectCableAsset(models, materials);
    EnhancePolarSnowMaterials(materials);
    wheelTracks_.InjectAssets(nodes, models, materials);
    runtimeLights_.ReserveSlots(materials, lights);

    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node && node->GetName() == "we_sky_earth_surface")
        {
            if (IsAntarcticTake())
            {
                // The South Pole faces the camera that climbs out of the shaft; the frost reads
                // bright under the array's light, so no albedo lift.
                ConfigureEarthSurface(*node, models, materials, -90.0f, 20.0f, glm::vec3(1.05f, 1.1f, 1.25f));
            }
            else
            {
                // Place the North Atlantic under the engine crown so the pullback reveals coastal
                // land and open ocean, and lift the low-reflectance satellite colours under the
                // shot's side lighting.
                ConfigureEarthSurface(*node, models, materials, 31.0f, -66.0f, glm::vec3(2.55f, 2.65f, 3.4f));
            }
        }
        if (node && IsDynamicBakeRoot(*node))
        {
            ExcludeFromBake(*node);
        }
        if (node && IsNoCollisionModule(node->GetName()))
        {
            Assets::NodeUtils::SetRayCastVisibleRecursive(node, false);
        }
        if (node && IsDeepSpaceLayer(node->GetName()))
        {
            DisableModelLodsRecursive(*node, models);
        }
    }
}

void NextWanderingGameInstance::OnSceneLoaded()
{
    Assets::Scene& scene = GetEngine().GetScene();
    levelIndex_ = NextWandering::FLevelIndex::Build(scene, config_.Shot.PathName);
    wheelTracks_.Bind(scene, levelIndex_.Terrains);
    for (const NextWandering::FTrailPath& trail : levelIndex_.Trails)
    {
        wheelTracks_.LayTrail(trail);
    }

    if (menuPending_)
    {
        menuPending_ = false;
        menuLive_ = true;
        auto sky = config_.Atmosphere;
        // Use the gameplay daylight rig, with denser drifting snow on the title set.
        sky.FogRadiance *= 1.12f;
        sky.FogMaxOpacity = 0.80f;
        sky.FogHeightFalloff = 0.105f;
        sky.FogBaseHeight = 1.0f;
        sky.FogDensity = 0.036f;
        sky.FogStartDistance = 9;
        auto& settings = GetEngine().GetUserSettings();
        const auto exposure = NextWandering::FAtmosphere::ComputeExposureDirector(0.f, false);
        settings.AutoExposureMinEV = exposure.MinEV;
        settings.AutoExposureMaxEV = exposure.MaxEV;
        settings.AutoExposureCompensationEV = exposure.CompensationEV;
        NextWandering::FAtmosphere::ApplyForShot(scene, sky, 0.f, false, {}, false, cinemaGrade_);
        suitPlayer_.OnSceneLoaded(scene);
        UpdateMenuScene(0.f);
        wheelTracks_.UpdateVisuals(activeCamera_.Position, wheelTrackGeometry_);
        scene.MarkTransformDirty();
        return;
    }
    liveWatcher_.OnSceneLoaded();
    cinemaInputAge_ = 0.0f; // show the cinema key hints once at the start
    NextWandering::FAtmosphere::Apply(scene, config_.Atmosphere);

    vehicle_.SetTrailLanes(levelIndex_.TrailLanes);
    cameraRail_.SetKeys(levelIndex_.CameraKeys);
    orbitLayers_.clear();
    stationOrigin_ = glm::vec3(0.0f);
    orbitRebased_ = false;
    if (levelIndex_.StationHeroNode && cameraRail_.HasKeys())
    {
        const std::shared_ptr<Assets::Node> layers[] = {
            levelIndex_.EarthArcNode, levelIndex_.EarthLimbNode, levelIndex_.SunNode,
            levelIndex_.StarsNode, levelIndex_.StationHeroNode,
        };
        // The bundled orbital layers are separate scene roots. Custom scenes may group them
        // under other nodes, whose local transforms cannot be shifted by a world-space offset.
        if (std::all_of(std::begin(layers), std::end(layers),
                        [](const auto& node) { return !node || node->GetParent() == nullptr; }))
        {
            stationOrigin_ = levelIndex_.StationHeroNode->Translation();
            for (const auto& node : layers)
            {
                if (node)
                {
                    orbitLayers_.emplace_back(node, node->Translation());
                }
            }
        }
    }
    if (cameraRail_.Duration() > 1.0f)
    {
        shotClock_.Configure(cameraRail_.Duration(), config_.Shot.BeatTimes);
    }
    SelectFleet();
    convoy_.Bind(levelIndex_, config_.Vehicle.WheelRadius);
    plume_.Bind(levelIndex_.Plumes);
    if (!NextWandering::northSample) suitPlayer_.OnSceneLoaded(scene);
    winch_.OnSceneLoaded(scene);
    bogged_.clear();
    vehicle_.ClearRuts();
    winch_.BindAnchors(levelIndex_.WinchAnchors, config_.Winch);
    // A rebuilt scene starts the haul over: fresh contracts, every prop at its depot, full tanks.
    // Each take plays its own haul map (gameplay.json "contracts").
    haul_.Bind(scene, levelIndex_, GetEngine().GetPhysicsEngine());
    earthPoleAxis_ = glm::vec3(0.0f, 1.0f, 0.0f);
    antarcticIgniteDir_ = earthPoleAxis_;
    if (levelIndex_.EarthArcNode)
    {
        earthPoleAxis_ = glm::normalize(levelIndex_.EarthArcNode->WorldRotation() * glm::vec3(0.0f, 1.0f, 0.0f));
        if (IsAntarcticTake() && cameraRail_.HasKeys())
        {
            // Place the ignition wave origin on the planet surface just ahead and slightly right
            // of the camera at ignition start, so the first near-field engine clusters burst in
            // on screen-right and streak diagonally across the lower-right frame (ref 67.5 s).
            const NextWandering::FCameraSample sample = cameraRail_.Sample(NextWandering::AntarcticStages::kIgnitionStart);
            const glm::vec3 centre = levelIndex_.EarthArcNode->WorldTranslation();
            const glm::vec3 rel = sample.Position - centre;
            const glm::vec3 fwd = sample.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
            const glm::vec3 right = sample.Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 ray = glm::normalize(fwd + right * 0.22f);
            const float r = levelIndex_.EarthRadius > 1.0f ? levelIndex_.EarthRadius : 6371.0f;
            const float b = glm::dot(rel, ray);
            const float c = glm::dot(rel, rel) - r * r;
            const float disc = b * b - c;
            if (disc > 0.0f)
            {
                const float hitT = std::max(0.0f, -b - std::sqrt(disc));
                antarcticIgniteDir_ = glm::normalize(rel + ray * hitT);
            }
            else
            {
                antarcticIgniteDir_ = glm::length(rel) > 1.0f ? glm::normalize(rel) : earthPoleAxis_;
            }
        }
    }
    {
        // The orbital map frames the same area as the drivability minimap, around its mean ground
        // height (the shaft of the second take does not count: it would sink the frame by kilometres).
        const NextWandering::FHaulMinimap& mm = haul_.Minimap();
        float sum = 0.0f;
        int n = 0;
        for (int i = 0; i <= 8; ++i)
        {
            for (int j = 0; j <= 8; ++j)
            {
                const glm::vec2 p = glm::mix(mm.Min, mm.Max, glm::vec2(i, j) / 8.0f);
                const float h = levelIndex_.SampleGroundHeight(p.x, p.y, 0.0f);
                if (h < config_.Map.PitBelowY && glm::length(p - config_.Map.PitCenter) < config_.Map.PitRadius)
                {
                    continue;
                }
                sum += h;
                ++n;
            }
        }
        orbitalMap_.Reset();
        orbitalMap_.SetArea(mm.Min, mm.Max, n > 0 ? sum / static_cast<float>(n) : 0.0f);
        mapConsole_ = {};
        mapHover_.clear();
    }
    motion_.Bind(scene, GetEngine().GetPhysicsEngine(), levelIndex_.Terrains);
    truckFuel_.assign(convoy_.Count(), -1.0f);
    playerTruckIdx_ = -1;
    refuelingNow_ = false;
    lastStageMask_ = 0xFFFFFFFFu;

    convoy_.Update(shotClock_.ShotTime());
    motion_.Update(shotClock_.ShotTime(), true, 0.0f, {}, nullptr);
    plume_.Update(shotClock_.DecorTime());
    previousShotTime_ = shotClock_.ShotTime();
    activeCamera_ = cameraRail_.Sample(previousShotTime_);
    weatherWasInShot_ = true;
    weatherHandoffSeconds_ = 0.0f;
    UpdateShotStageVisuals(previousShotTime_, 0.0f);
    UpdateSnowfall(previousShotTime_, 0.0f, true);
    UpdateVehicleAo();
    haul_.UpdateVisuals(scene, GetEngine().GetPhysicsEngine(), true, true, true, 0.0f);
    runtimeLights_.Update(scene, levelIndex_, activeCamera_.Position, -1, true, false,
                          (lastStageMask_ & 1u) != 0u, previousShotTime_, shotClock_.DecorTime(),
                          runtimeLightsEnabled_);
    scene.MarkTransformDirty();
    sceneReady_ = true;
    loadingTake_ = false;
    if (NextWandering::northSample)
    {
        if (!haul_.Book().BeginShift() || !IsFleetTruck(0) || !BoardTruck(0))
            throw std::runtime_error("North sample requires a bound carrier and contract");
        cameraHandoff_.Cancel();
        PushToast("北风线 · 已装车   W 前进   S 制动   M 调度台", 7.0f);
        soundscape_.Cue("shiftStart");
    }
    else if (startShift_)
    {
        StartWork();
    }

    SPDLOG_INFO("[NextWandering] bound {} camkeys, {} transporters, {} plumes, {} winch anchors, {} ice bodies, "
                "{} deck bodies, {} moving parts, {} route vehicles",
                cameraRail_.KeyCount(), convoy_.Count(), levelIndex_.Plumes.size(), levelIndex_.WinchAnchors.size(),
                levelIndex_.IceBridgeBodyIds.size(), levelIndex_.DeckBodyIds.size(), motion_.PartCount(),
                motion_.VehicleCount());
    if (liveWatcher_.RebuildCount() > 0)
    {
        PushToast(fmt::format("SCAD 热重建 #{} 完成", liveWatcher_.RebuildCount()));
    }
}

void NextWanderingGameInstance::OnSceneUnloaded()
{
    StopRumble();
    SetBreak(EBreak::None);
    if (workLive_)
    {
        SaveWork(true);
        workLive_ = false;
    }
    for (int i = 0; i < 2; ++i) StopSemi(i);
    prologue_ = {};
    filmCurtain_ = -1.0f;
    storyPrimed_ = false;
    briefOpen_ = false;
    hand_ = {};
    carrying_ = -1;
    carryTruck_ = -1;
    haul_.ClearHeld();
    hud_.ClearRadio();
    StopRadioAudio();
    wheelTracks_.Clear();
    shotPlasma_ = {};
    snowfall_ = {};
    vehicleAo_.Clear();
    menuLive_ = false;
    sceneReady_ = false;
    CloseReview();
    UpdateDriveAudio(0.0f, false);
    UpdateShotMusic(false);
    StopSoundscape();
    ReleaseWinch();
    winch_.OnSceneUnloaded();
    vehicle_.Exit(GetEngine().GetPhysicsEngine());
    access_ = {};
    suitPlayer_.OnSceneUnloaded();
    convoy_.Clear();
    haul_.Clear();
    motion_.Clear();
    plume_.Clear();
    orbitLayers_.clear();
    orbitRebased_ = false;
    cameraRail_.Clear();
    cameraHandoff_.Cancel();
    orbitalMap_.Reset();
    mapConsole_ = {};
    mapHover_.clear();
    mode_ = EMode::Shot;
    UpdateDriveMouseMode();
}

void NextWanderingGameInstance::OnDestroy()
{
    OnSceneUnloaded();
    dualSense_.Disconnect();
    controller_.reset();
}

void NextWanderingGameInstance::ClearInputState()
{
    StopRumble();
    winchPicker_ = false;
    stick_ = {};
    throttle_ = brake_ = 0.f;
    sprint_ = walk_ = reel_ = false;
    keyForward_ = false;
    keyBack_ = false;
    keyLeft_ = false;
    keyRight_ = false;
    keyUp_ = false;
    keyDown_ = false;
    keyFast_ = false;
    keyWalk_ = false;
    keySpace_ = false;
    keyWinchReel_ = false;
    jumpQueued_ = false;
    rmbDown_ = false;
    lmbDown_ = false;
    hasLastMouse_ = false;
}

bool NextWanderingGameInstance::WantsDriveMouseLook() const
{
    return sceneReady_ && (mode_ == EMode::Drive || mode_ == EMode::Foot) && !startupSplash_ && break_ == EBreak::None &&
           access_.truck < 0 && !winchPicker_ && !northDispatch_ && !showControls_ && !orbitalMap_.IsOpen() &&
           !orbitalMap_.IsVisible() && !review_.Open() && !prologue_.Active &&
           haul_.Reveal == EReveal::None && !DevTools::FUiDevPanels::Get().IsConsoleOpen() &&
           !devPerfPanel_.IsExpanded();
}

void NextWanderingGameInstance::UpdateDriveMouseMode()
{
    const bool look = WantsDriveMouseLook();
    if (driveMouseLook_ != look)
    {
        driveMouseLook_ = look;
        hasLastMouse_ = false;
        rmbDown_ = lmbDown_ = false;
    }

    // Hidden validation windows use synthetic absolute mouse coordinates.
    if (GetEngine().GetOptions().AgentValidation) return;
    SDL_Window* window = GetEngine().GetWindow().Handle();
    if (window && SDL_GetWindowRelativeMouseMode(window) != look)
    {
        SDL_SetWindowRelativeMouseMode(window, look);
        hasLastMouse_ = false;
    }
}

void NextWanderingGameInstance::EnterFootRoam()
{
    if (!sceneReady_)
    {
        return;
    }
    ClearInputState();
    // Trucks the player parked earlier go back to where they were left.
    convoy_.Update(shotClock_.ShotTime(), -1, true);

    // Place the winter-suit scout beside the truck they drove last (the lead transporter the first
    // time) so the 8x8 CN171-11 rig and the towering Planetary Engine are in view at once.
    glm::vec3 spawnPos(0.0f, 0.0f, 180.0f);
    float spawnYaw = 0.0f;
    int spawnTruck = (playerTruckIdx_ >= 0 && static_cast<size_t>(playerTruckIdx_) < convoy_.Count()) ? playerTruckIdx_ : 0;
    if (playerTruckIdx_ < 0 && !config_.RoamStart.empty())
    {
        // The take's haul starts at a site of its own (the S-1 garage, not the film's plaza): land
        // beside the truck parked nearest it.
        if (const NextWandering::FSiteMarker* site = haul_.FindSite(config_.RoamStart))
        {
            float dist = 0.0f;
            if (const int nearest = FindNearestTruck(site->Position, 1.0e6f, dist); nearest >= 0)
            {
                spawnTruck = nearest;
            }
        }
    }
    if (convoy_.Count() > 0)
    {
        const NextWandering::FConvoyPose lead = convoy_.CurrentPose(spawnTruck);
        const glm::vec3 rigForward = lead.Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
        auto step = haul_.Book().Setup(spawnTruck).CabStep();
        step.z = -step.z - 0.55f;
        spawnPos = lead.Position + lead.Rotation * step;
        spawnYaw = std::atan2(-rigForward.x, -rigForward.z);
    }
    else
    {
        spawnPos = activeCamera_.Position;
        spawnPos.x = std::clamp(spawnPos.x, -420.0f, 420.0f);
        spawnPos.z = std::clamp(spawnPos.z, -420.0f, 420.0f);
    }
    spawnPos.y = levelIndex_.SampleGroundHeight(spawnPos.x, spawnPos.z, spawnPos.y);

    cameraHandoff_.Begin(activeCamera_, 0.65f);
    suitPlayer_.Spawn(GetEngine().GetPhysicsEngine(), spawnPos, spawnYaw);
    mode_ = EMode::Foot;
    PushToast("镜头已定格 · 着陆勘路", 3.2f);
    PushToast("按 Esc 查看操作说明", 3.2f);
}

int NextWanderingGameInstance::FindNearestTruck(const glm::vec3& worldPos, float maxDistance, float& outDistance) const
{
    // The convoy only knows the pose a truck had before the player took it; the live one is the
    // vehicle's own.
    const int active = ActiveTruck();
    int best = -1;
    float bestDist = maxDistance;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (!IsFleetTruck(i))
        {
            continue;
        }
        const glm::vec3 p = (i == active) ? vehicle_.GroundPosition() : convoy_.CurrentPose(i).Position;
        const float d = glm::length(p - worldPos);
        if (d <= bestDist)
        {
            bestDist = d;
            best = i;
        }
    }
    outDistance = bestDist;
    return best;
}

void NextWanderingGameInstance::ParkActiveTruck()
{
    const int idx = ActiveTruck();
    if (idx < 0)
    {
        return;
    }
    ReleaseWinch();
    if (static_cast<size_t>(idx) < truckFuel_.size())
    {
        truckFuel_[static_cast<size_t>(idx)] = vehicle_.FuelLiters();
    }
    NextWandering::FConvoyPose pose{};
    bogged_.resize(convoy_.Count());
    bogged_[idx] = NeedsSupport(idx);
    pose.Position = vehicle_.GroundPosition();
    pose.Rotation = vehicle_.BodyRotation();
    if (semis_[focus_].Body) ParkSemi(focus_);
    semiCamera_ = false;
    vehicle_.Exit(GetEngine().GetPhysicsEngine());
    convoy_.Park(idx, pose);
}

bool NextWanderingGameInstance::NeedsSupport(int index) const
{
    if (index < 0) return false;
    if (index == ActiveTruck())
        return vehicle_.Overturned() || (vehicle_.RutDepth() >= 0.72f && vehicle_.SpeedKmh() < 4.f);
    const auto up = convoy_.CurrentPose(index).Rotation * glm::vec3(0,1,0);
    return up.y < 0.38f || (static_cast<size_t>(index) < bogged_.size() && bogged_[index]);
}

void NextWanderingGameInstance::RigSupport()
{
    const int current = ActiveTruck();
    if (current < 0 || vehicle_.SpeedKmh() > 2.f)
    {
        PushToast("请停稳再接救援索");
        return;
    }
    const bool stranded = NeedsSupport(current);
    float nearest = 26.f;
    int other = -1;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (i == current || !IsFleetTruck(i) || NeedsSupport(i) == stranded) continue;
        const auto pose = convoy_.CurrentPose(i);
        const float distance = glm::distance(vehicle_.GroundPosition(), pose.Position);
        if (GetEngine().GetOptions().AgentValidation)
            SPDLOG_INFO("[NW assistance] vehicle {} candidate {} distance {:.2f} m", current, i, distance);
        if (distance >= 10.f && distance <= nearest)
        {
            nearest = distance;
            other = i;
        }
    }
    if (other < 0)
    {
        PushToast("需一辆受困车和一辆支援车 · 相距 10–26 米停稳");
        return;
    }
    // The parked vehicle is a fixed anchor. Hand control back to the casualty
    // so its wheels, load, trailer and winch all use the live physics body.
    const int helper = stranded ? other : current;
    if (!stranded && !BoardTruck(other)) return;
    const auto pose = convoy_.CurrentPose(helper);
    const auto nose = pose.Rotation * glm::vec3(1,0,0);
    const float reach = haul_.Book().Setup(helper).Scout() ? 2.65f : 5.6f;
    const auto anchor = pose.Position + glm::vec3(0,1.1f,0) +
        nose * (glm::dot(vehicle_.BodyPosition() - pose.Position, nose) >= 0.f ? reach : -reach);
    ReleaseWinch();
    winch_.AttachSupport(vehicle_, anchor, TruckCode(helper));
    PushToast(fmt::format("{} 驻车支援 · 已接管 {} · 按住 F 绞收", TruckCode(helper), TruckCode(ActiveTruck())), 4.f);
}

void NextWanderingGameInstance::SyncCargoLoad()
{
    SyncCargoLoad(vehicle_);
}

void NextWanderingGameInstance::SyncCargoLoad(NextWandering::FTransporterVehicle& rig)
{
    if (const int idx = rig.TransporterIndex(); idx >= 0)
    {
        const auto& book = haul_.Book();
        const auto payload = book.Payload(idx);
        const float hauled = book.Towing(idx) ? book.Payload(book.Carrier(idx)).Kg : payload.Kg;
        const float reference = book.Setup(idx).Scout() ? 1500.f : 4150.f;
        const float factor = std::min(1.f, hauled / reference) - (book.Flatbed(idx) ? 0.10f : 0.f);
        rig.SetExpedition(book.Expedition());
        const int trailer = book.TrailerOf(idx);
        rig.SetCargoLoad(factor, payload, trailer >= 0 ? book.TrailerTare(trailer) + hauled : 0.f);
    }
}

bool NextWanderingGameInstance::BoardTruck(int idx)
{
    driftSeconds_ = exitSnowSeconds_ = slippingSeconds_ = 0.0f;
    const NextWandering::FTransporterNodeSet* rig = convoy_.GetTransporter(idx);
    if (!rig || !IsFleetTruck(idx)) return false;
    if (idx != ActiveTruck())
    {
        // The truck left on foot stays where it stands.
        haul_.EndService(); // Release the parked chassis before Enter changes its local origin.
        ParkActiveTruck();
        const NextWandering::FConvoyPose pose = convoy_.CurrentPose(idx);
        NextPhysics* physics = GetEngine().GetPhysicsEngine();
        if (!vehicle_.Enter(physics, idx, *rig, pose, config_.Vehicle, levelIndex_.IceBridgeBodyIds,
                            levelIndex_.DeckBodyIds, haul_.Book().Setup(idx)))
        {
            PushToast("无法启动运载车物理底盘");
            return false;
        }
        const float fuel = static_cast<size_t>(idx) < truckFuel_.size() ? truckFuel_[static_cast<size_t>(idx)] : -1.0f;
        vehicle_.SetFuel(fuel < 0.0f ? vehicle_.FuelCapacity() : fuel);
        winch_.Reset();
        vehicleCamera_.Reset(vehicle_);
    }
    playerTruckIdx_ = idx;
    cabSide_ = -1.0f;
    SelectSemi();
    if (haul_.Book().Towing(idx) && !semis_[focus_].Body && !StartSemi())
    {
        haul_.Book().Uncouple(idx);
        PushToast("无法恢复连接 · 挂车已驻车");
    }
    SyncCargoLoad();
    haul_.ResetShockTracking();
    suitPlayer_.Despawn();
    ClearInputState();
    cameraHandoff_.Begin(activeCamera_, 0.9f);
    mode_ = EMode::Drive;
    return true;
}

void NextWanderingGameInstance::TryBoardNearestTransporter()
{
    if (!sceneReady_ || mode_ != EMode::Foot)
    {
        return;
    }
    float dist = 0.0f;
    const int idx = NearbyAccess(false, dist);
    if (idx < 0)
    {
        PushToast("请走到驾驶室车门旁");
        return;
    }
    if (suitPlayer_.OnGround() || suitPlayer_.Jump() == NextWandering::EFootJump::None)
    {
        BeginCabAccess(idx, true);
    }
}

void NextWanderingGameInstance::ReturnToShotLossless()
{
    if (!sceneReady_ || mode_ == EMode::Shot)
    {
        return;
    }
    // The truck in play stays where it was left for the next roam; the film moves every truck as
    // a pure function of shotTime again.
    ParkActiveTruck();
    suitPlayer_.Despawn();
    convoy_.Update(shotClock_.ShotTime(), -1, false);

    ClearInputState();
    cameraHandoff_.Begin(activeCamera_, 0.65f);
    orbitalMap_.Reset();
    mode_ = EMode::Shot;
}

void NextWanderingGameInstance::HaulInteract(bool returnCargo)
{
    const int truck = ActiveTruck();
    if (truck < 0)
    {
        return;
    }
    const NextWandering::FSiteMarker* site = haul_.FreightSite(truck, vehicle_.GroundPosition());
    if (!site)
    {
        PushToast("不在站点作业圈内");
        return;
    }
    if (std::abs(vehicle_.ForwardSpeedMs()) > kHaulMaxSpeedMs)
    {
        PushToast("先停稳再装卸");
        return;
    }
    NextWandering::FHaulBook& book = haul_.Book();
    const int previous = book.Tracked();
    const bool wasComplete = book.ShiftComplete();
    const NextWandering::FHaulResult res = returnCargo ? book.ReturnAt(truck, site->Id) : book.Interact(truck, site->Id);
    if (workLive_ && res.Ok)
    {
        stations_[truck] = site->Id;
        saveDirty_ = true;
        if ((!wasComplete && book.ShiftComplete()) || (book.Expedition() && site->Id == "bridge_w"))
            Checkpoint();
    }
    SyncCargoLoad();
    if (res.Ok && res.Action != NextWandering::EHaulAction::None)
    {
        PlayMechanism("release", 0.2f);
        BeginHoist(res.Cargo == "girder" ? 2.2f : res.Cargo == "flint_bulk" ? 1.5f : 0.9f);
    }
    if (res.Ok && res.Action == NextWandering::EHaulAction::Unload && driveAudio_)
    {
        if (auto* audio = GetEngine().GetAudio())
        {
            audio->PlaySfx("assets/sounds/nextwandering/received.wav", 0.62f);
        }
    }
    AnnounceHaul(res, truck, previous, wasComplete);
}

void NextWanderingGameInstance::AnnounceHaul(const NextWandering::FHaulResult& res, int truck, int previous, bool wasComplete)
{
    NextWandering::FHaulBook& book = haul_.Book();
    if (!res.Completed.empty())
    {
        if (book.Expedition() && mode_ == EMode::Drive && break_ == EBreak::None)
        {
            for (const auto& id : res.Completed)
            {
                if (id != "west_bridge" && id != "ridge_station") continue;
                haul_.Reveal = id == "west_bridge" ? EReveal::Bridge : EReveal::Ridge;
                haul_.RevealTime = 0.f;
                briefOpen_ = false;
                hud_.ClearRadio();
                StopRadioAudio();
                ClearInputState();
                cameraHandoff_.Begin(activeCamera_, 0.75f);
                return;
            }
        }
        if (!wasComplete && book.ShiftComplete())
        {
            if (NextWandering::northSample)
            {
                hud_.Notify(NextWandering::Ui::ENoticeKind::Milestone, "北风线 · 供热恢复",
                            "风标站开始回传气象数据，按 Enter 查看交班记录", 8.0f);
                return;
            }
            if (IsAntarcticTake())
            {
                hud_.Notify(NextWandering::Ui::ENoticeKind::Milestone, "两翼接力 · 交班完成",
                            "井沿复电，衬砌转入连续作业。停车按 Enter 查看交班记录", 8.0f);
                return;
            }
            hud_.Notify(NextWandering::Ui::ENoticeKind::Milestone, "西线复通 · 交班完成",
                        "西脊收到，已恢复值守。停车按 Enter 查看交班记录", 8.0f);
            return;
        }
        for (const std::string& id : res.Completed)
        {
            const int c = book.FindContract(id);
            if (c < 0)
            {
                continue;
            }
            const NextWandering::FContractDef& def = book.Contracts()[static_cast<size_t>(c)];
            if (c == previous && book.Tracked() >= 0 && book.Tracked() != previous)
            {
                const auto& next = book.Contracts()[static_cast<size_t>(book.Tracked())];
                const auto dest = haul_.Destination(truck, vehicle_.GroundPosition());
                if (book.Expedition() && (def.Id == "recover_light" || def.Id == "recover_heavy"))
                {
                    haul_.BeginService(def.Id == "recover_light" ? book.Light() : book.Heavy(), false);
                    hud_.Notify(NextWandering::Ui::ENoticeKind::Handoff, def.Reward,
                                "按 M 再按 Enter 接管 · " + next.Title, 10.f);
                    continue;
                }
                if (book.Expedition() && def.Id == "first_flint")
                {
                    hud_.Notify(NextWandering::Ui::ENoticeKind::Handoff, "东谷重载救援 · 返回车库",
                                "轻卡停入 02 车位，按 T 进入车库选维修斗，安装后按 T 装件", 12.f);
                    continue;
                }
                const int relay = RelayTruck();
                if (relay >= 0)
                {
                    hud_.Notify(NextWandering::Ui::ENoticeKind::Handoff, "第二环 · 西翼空车可接力",
                                "按 M 定位 " + TruckCode(relay) + "，或原车沿外环返回总库", 8.0f);
                    continue;
                }
                const auto action = dest.Carrier >= 0 ? "按 M 定位 " + TruckCode(dest.Carrier) : "前往" + book.SiteName(dest.Site);
                hud_.Notify(NextWandering::Ui::ENoticeKind::Handoff,
                            fmt::format("{} · {}", next.Title, action),
                            fmt::format("{}已完成 · {}", def.Title, def.Reward), 7.0f);
                continue;
            }
            hud_.Notify(NextWandering::Ui::ENoticeKind::Milestone, def.Title, def.Reward);
        }
        return;
    }
    // Loading names what went on the truck; the cargo's own line says what it is.
    std::string detail;
    if (res.Ok && res.Action == NextWandering::EHaulAction::Load)
    {
        if (const NextWandering::FCargoTypeDef* type = book.CargoType(res.Cargo)) detail = type->Desc;
    }
    hud_.Notify(res.Ok ? NextWandering::Ui::ENoticeKind::Success : NextWandering::Ui::ENoticeKind::Warning, res.Message,
                detail, detail.empty() ? 0.0f : 7.0f);
}

void NextWanderingGameInstance::ServiceFleet()
{
    auto& book = haul_.Book();
    const int active = ActiveTruck();
    if (active < 0 || std::abs(vehicle_.ForwardSpeedMs()) > 0.5f)
    {
        PushToast("请停稳后支援");
        return;
    }
    const auto pos = vehicle_.GroundPosition();
    const auto* site = haul_.SiteAt(pos);
    const bool base = site && book.IsGarage(site->Id);
    const auto setup = book.Setup(active);
    if (base && setup.Service()) book.Restock(active);
    auto transfer = [&](int source, int target)
    {
        if (!book.Setup(source).Service()) return false;
        const float fuel = target == active ? vehicle_.FuelLiters() : truckFuel_[target];
        const int liters = fuel < 0 ? 0 : static_cast<int>(vehicle_.FuelCapacity() - fuel);
        const int used = book.Supply(source, target, liters);
        if (used <= 0) return false;
        const bool repair = book.Setup(source).Repair();
        if (!repair)
        {
            if (target == active) vehicle_.Refuel(static_cast<float>(used));
            else truckFuel_[target] += used;
        }
        SyncCargoLoad();
        PushToast(fmt::format("{} · {} {}{} · 余量 {}", TruckCode(target), repair ? "修复" : "补油",
                              used, repair ? "%" : " L", book.Stock(source)));
        Checkpoint();
        return true;
    };
    std::vector<std::pair<float, int>> nearby;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (i == active || !IsFleetTruck(i)) continue;
        const float d = glm::distance(convoy_.CurrentPose(i).Position, pos);
        if (d <= 16.f) nearby.emplace_back(d, i);
    }
    std::sort(nearby.begin(), nearby.end());
    for (const auto& other : nearby)
        if (transfer(active, other.second) || transfer(other.second, active)) return;
    if (transfer(active, active)) return;
    if (base && setup.Service())
    {
        Checkpoint();
        SyncCargoLoad();
        PushToast(setup.Repair() ? "维修零件已补满 · 100 件" : "油罐已补满 · 600 L");
    }
    else PushToast("靠近需要支援的车辆至 16 米内 · 停稳按 T 补给");
}

bool NextWanderingGameInstance::HasSupportPartner(int* outPartner) const
{
    const int current = ActiveTruck();
    if (current < 0) return false;
    const bool stranded = NeedsSupport(current);
    float nearest = 26.f;
    int other = -1;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (i == current || !IsFleetTruck(i) || NeedsSupport(i) == stranded) continue;
        const float distance = glm::distance(vehicle_.GroundPosition(), convoy_.CurrentPose(i).Position);
        if (distance >= 10.f && distance <= nearest)
        {
            nearest = distance;
            other = i;
        }
    }
    if (outPartner) *outPartner = other;
    return other >= 0;
}

bool NextWanderingGameInstance::CanServiceHere() const
{
    const auto& book = haul_.Book();
    const int active = ActiveTruck();
    if (active < 0 || !book.BedSwapEnabled()) return false;
    const auto pos = vehicle_.GroundPosition();
    const auto* site = haul_.SiteAt(pos);
    const bool base = site && book.IsGarage(site->Id);
    const auto setup = book.Setup(active);
    if (base && setup.Service())
    {
        const int maxStock = setup.Repair() ? 100 : 600;
        if (book.Stock(active) < maxStock) return true;
    }
    auto canTransfer = [&](int source, int target)
    {
        const auto sSetup = book.Setup(source);
        if (!sSetup.Service() || book.Stock(source) <= 0) return false;
        if (sSetup.Repair()) return book.Damage(target) > 0.5f;
        const float fuel = target == active ? vehicle_.FuelLiters() : truckFuel_[target];
        return fuel >= 0.f && (vehicle_.FuelCapacity() - fuel) >= 1.f;
    };
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (i == active || !IsFleetTruck(i)) continue;
        if (glm::distance(convoy_.CurrentPose(i).Position, pos) <= 16.f &&
            (canTransfer(active, i) || canTransfer(i, active)))
        {
            return true;
        }
    }
    return canTransfer(active, active);
}

bool NextWanderingGameInstance::CanReturnCargoHere()
{
    if (mode_ != EMode::Drive || !vehicle_.IsActive() || !haul_.Book().BedSwapEnabled()) return false;
    const int truck = ActiveTruck();
    if (truck < 0 || std::abs(vehicle_.ForwardSpeedMs()) > kHaulMaxSpeedMs) return false;
    const NextWandering::FSiteMarker* site = haul_.FreightSite(truck, vehicle_.GroundPosition());
    if (!site) return false;
    return haul_.Book().CanReturnAt(truck, site->Id);
}

NextWanderingGameInstance::EDriveContext NextWanderingGameInstance::EvaluateDriveContext(
    std::string* outWhere, std::string* outAction, std::string* outNote, bool* outReady)
{
    if (outWhere) outWhere->clear();
    if (outAction) outAction->clear();
    if (outNote) outNote->clear();
    if (outReady) *outReady = false;
    if (mode_ != EMode::Drive || !vehicle_.IsActive()) return EDriveContext::None;
    const int truck = ActiveTruck();
    if (truck < 0) return EDriveContext::None;

    const glm::vec3 pos = vehicle_.GroundPosition();
    auto& book = haul_.Book();
    // 1. Cargo load / unload at a freight site takes top priority.
    if (const NextWandering::FSiteMarker* fsite = haul_.FreightSite(truck, pos))
    {
        const auto preview = book.Interact(truck, fsite->Id, true);
        if (preview.Ok)
        {
            if (outWhere) *outWhere = book.SiteName(fsite->Id);
            if (outAction) *outAction = preview.Message;
            if (outReady) *outReady = std::abs(vehicle_.ForwardSpeedMs()) <= kHaulMaxSpeedMs;
            return EDriveContext::Cargo;
        }
    }

    // 2. Garage workshop entry when parked empty in bay.
    if (book.BedSwapEnabled())
    {
        const auto* site = haul_.SiteAt(pos);
        if (site && site->Id == book.GarageSite() && !semis_[focus_].Body && InGarageBay(truck) && book.Bay(truck).empty())
        {
            const bool stopped = std::abs(vehicle_.ForwardSpeedMs()) <= 0.5f;
            if (outWhere) *outWhere = book.SiteName(site->Id);
            if (outAction) *outAction = "车辆改装";
            if (outNote && !stopped) *outNote = "先停稳";
            if (outReady) *outReady = stopped;
            return EDriveContext::Garage;
        }
    }

    // 3. Semi-trailer hitch when equipped with fifth wheel and aligned.
    if (book.Semi() >= 0 && book.Saddle(truck) && !book.Towing(truck) && HitchProblem().empty())
    {
        if (outWhere) *outWhere = focus_ ? "S05 长半挂" : "S04 半挂";
        if (outAction) *outAction = "挂接半挂车";
        if (outReady) *outReady = true;
        return EDriveContext::HitchSemi;
    }

    // 4. Fleet tow rescue when near a stranded teammate (or stranded near a helper).
    int partner = -1;
    if (HasSupportPartner(&partner))
    {
        const bool stopped = vehicle_.SpeedKmh() <= 2.f;
        if (outWhere) *outWhere = TruckCode(partner) + " · 车队救援";
        if (outAction) *outAction = "接驳救援索";
        if (outNote && !stopped) *outNote = "先停稳";
        if (outReady) *outReady = stopped;
        return EDriveContext::RigSupport;
    }

    // 5. Fleet field repair / refuel / garage service restock.
    if (CanServiceHere())
    {
        const bool stopped = std::abs(vehicle_.ForwardSpeedMs()) <= 0.5f;
        if (outWhere) *outWhere = "车队支援";
        if (outAction) *outAction = "补给 / 维修";
        if (outNote && !stopped) *outNote = "先停稳";
        if (outReady) *outReady = stopped;
        return EDriveContext::ServiceFleet;
    }

    // 6. Self-upright when overturned and no separate fleet rescue is required.
    if (vehicle_.Overturned())
    {
        bool otherHealthy = false;
        if (NeedsSupport(truck))
        {
            for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
            {
                if (i != truck && IsFleetTruck(i) && !NeedsSupport(i)) { otherHealthy = true; break; }
            }
        }
        if (!otherHealthy)
        {
            if (outWhere) *outWhere = "车辆翻覆";
            if (outAction) *outAction = "原地扶正";
            if (outReady) *outReady = true;
            return EDriveContext::Upright;
        }
    }

    return EDriveContext::None;
}

void NextWanderingGameInstance::TryDriveContextInteract()
{
    switch (EvaluateDriveContext())
    {
    case EDriveContext::Cargo:        HaulInteract(false); break;
    case EDriveContext::Garage:       OpenGarage(); break;
    case EDriveContext::HitchSemi:    ToggleSemi(); break;
    case EDriveContext::RigSupport:   RigSupport(); break;
    case EDriveContext::ServiceFleet: ServiceFleet(); break;
    case EDriveContext::Upright:      RecoverUpright(); break;
    case EDriveContext::None:
    default:
        // If inside a freight site while moving too fast, still show the helpful stop hint.
        if (const int truck = ActiveTruck(); truck >= 0)
        {
            if (haul_.FreightSite(truck, vehicle_.GroundPosition()))
            {
                HaulInteract(false);
            }
        }
        break;
    }
}

void NextWanderingGameInstance::CycleDriveCamera()
{
    const bool hasSaddle = haul_.Book().Saddle(ActiveTruck());
    if (hasSaddle)
    {
        if (semiCamera_)
        {
            semiCamera_ = false;
            cameraHandoff_.Cancel();
            if (vehicleCamera_.ViewMode() != NextWandering::FVehicleCamera::EViewMode::OrbitWheelWatch)
            {
                vehicleCamera_.ToggleViewMode();
            }
            return;
        }
        if (vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab)
        {
            semiCamera_ = true;
            cameraHandoff_.Cancel();
            return;
        }
    }
    vehicleCamera_.ToggleViewMode();
}

void NextWanderingGameInstance::RecoverToGarage()
{
    const int truck = ActiveTruck();
    const auto* garage = haul_.NearestGarage(vehicle_.GroundPosition());
    if (truck < 0 || !garage)
    {
        return;
    }
    glm::vec3 pos = garage->Position;
    const glm::quat rot = garage->Rotation;
    ReleaseWinch();
    driftSeconds_ = exitSnowSeconds_ = slippingSeconds_ = 0.0f;
    if (haul_.Book().BedSwapEnabled()) pos = GaragePose(truck, false, garage).Position;
    const int returned = haul_.Book().ReturnTruckCargo(truck);
    if (haul_.Book().Uncouple(truck) && !ResetSemi(focus_))
    {
        ParkSemi(focus_);
        PushToast("仓库车位被占 · 半挂留在原位");
    }
    if (workLive_)
    {
        stations_[truck] = garage->Id;
        saveDirty_ = true;
    }
    pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, pos.y);
    vehicle_.Recover(GetEngine().GetPhysicsEngine(), pos, rot);
    MoveSemi();
    haul_.ResetShockTracking();
    SyncCargoLoad();
    if (returned > 0 && haul_.Book().RequiredCount() > 0)
    {
        const auto dest = haul_.Destination(truck, vehicle_.GroundPosition());
        if (!dest.Site.empty())
        {
            hud_.Notify(NextWandering::Ui::ENoticeKind::Warning,
                        fmt::format("救援完成 · {} 件货物已退回", returned),
                        fmt::format("到{}停稳，按 T 重新装货", haul_.Book().SiteName(dest.Site)), 8.0f);
            return;
        }
    }
    const std::string where = haul_.Book().SiteName(garage->Id);
    PushToast(returned > 0 ? fmt::format("救援车已把车辆拖回{}，车上 {} 件货物退回原仓库", where, returned)
                           : "救援车已把车辆拖回" + where,
              3.6f);
}

void NextWanderingGameInstance::RecoverSuitToGarage()
{
    const auto* garage = haul_.NearestGarage(suitPlayer_.Position());
    if (!garage)
    {
        return;
    }
    glm::vec3 pos = garage->Position;
    const glm::quat rot = garage->Rotation;
    const glm::vec3 right = rot * glm::vec3(0.0f, 0.0f, 1.0f);
    pos -= right * 9.0f;
    pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, pos.y);
    const glm::vec3 fwd = rot * glm::vec3(1.0f, 0.0f, 0.0f);
    suitPlayer_.Despawn();
    suitPlayer_.Spawn(GetEngine().GetPhysicsEngine(), pos, std::atan2(-fwd.x, -fwd.z));
    cameraHandoff_.Cancel();
    PushToast("越过井口坠落，救援队把你吊回了" + haul_.Book().SiteName(garage->Id), 3.6f);
}

void NextWanderingGameInstance::LoadTakeHaul()
{
    NextWandering::FHaulMapArea area{};
    area.Min = config_.Map.Min;
    area.Max = config_.Map.Max;
    area.PitCenter = config_.Map.PitCenter;
    area.PitRadius = config_.Map.PitRadius;
    area.PitBelowY = config_.Map.PitBelowY;
    haul_.SetMapArea(area);
    haul_.LoadContracts(config_.Contracts);
}

// The map has no wall at the edge of the work area: past the warning band the backdrop ranges and
// the open ice beyond are still drivable. A truck that runs well past the edge is towed back inside,
// facing the middle of the area, like a garage recovery but without returning its cargo.
void NextWanderingGameInstance::UpdateTruckBounds()
{
    truckNearBoundary_ = false;
    if (!vehicle_.IsActive())
    {
        return;
    }
    const glm::vec3 ground = vehicle_.GroundPosition();
    if (config_.Bounds.Fallen(ground))
    {
        // Off the edge of the work area (the S-1 shaft): the rescue crew winches it up to the
        // nearest garage; like a recovery, the cargo goes back to its depots.
        const auto* garage = haul_.NearestGarage(ground);
        RecoverToGarage();
        vehicleCamera_.Reset(vehicle_);
        cameraHandoff_.Cancel();
        if (garage) PushToast("车辆越过井口坠落，救援队把它吊回了" + haul_.Book().SiteName(garage->Id), 3.6f);
        return;
    }
    const glm::vec2 p(ground.x, ground.z);
    const float inside = config_.Bounds.InsideDistance(p);
    truckNearBoundary_ = inside < config_.Bounds.WarningMarginMeters;
    if (inside > -config_.Bounds.TowBackMeters)
    {
        return;
    }
    const glm::vec2 back = config_.Bounds.Clamp(p, 25.0f);
    glm::vec3 pos(back.x, 0.0f, back.y);
    pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, ground.y);
    const glm::vec2 centre = (config_.Bounds.Min + config_.Bounds.Max) * 0.5f;
    const glm::vec2 dir = glm::normalize(centre - back);
    // Truck forward is local +X: yaw it onto (dir.x, 0, dir.y).
    const glm::quat facing = glm::angleAxis(std::atan2(-dir.y, dir.x), glm::vec3(0.0f, 1.0f, 0.0f));
    ReleaseWinch();
    vehicle_.Recover(GetEngine().GetPhysicsEngine(), pos, facing);
    MoveSemi();
    haul_.ResetShockTracking();
    vehicleCamera_.Reset(vehicle_);
    cameraHandoff_.Cancel();
    PushToast("车辆驶出了安全作业边界，救援车把它拖回了作业区", 3.6f);
}

void NextWanderingGameInstance::CycleTrackedContract()
{
    NextWandering::FHaulBook& book = haul_.Book();
    book.CycleTracked();
    const int tracked = book.Tracked();
    if (tracked < 0)
    {
        PushToast("没有可追踪的合同");
        return;
    }
    const NextWandering::FContractDef& def = book.Contracts()[static_cast<size_t>(tracked)];
    PushToast(fmt::format("追踪合同：{}", def.Title));
}

void NextWanderingGameInstance::ToggleOrbitalMap()
{
    // Whatever was held (throttle, a sprint) must not keep acting on the truck or the suit below.
    ClearInputState();
    orbitalMap_.Toggle();
    if (orbitalMap_.IsOpen())
    {
        const int cargoTruck = haul_.Destination(HaulTruck(), PlayerGround()).Carrier;
        const int carrier = cargoTruck >= 0 ? cargoTruck : RelayTruck();
        if (haul_.Book().IsSemi(carrier))
        {
            orbitalMap_.FlyTo(semis_[carrier - haul_.Book().Semi()].Pos);
        }
        else if (carrier >= 0 && IsFleetTruck(carrier))
        {
            mapConsole_.Tab = NextWandering::EMapTab::Fleet;
            mapConsole_.Selected = fmt::format("truck:{}", carrier);
            orbitalMap_.FlyTo(convoy_.CurrentPose(carrier).Position);
        }
    }
}

int NextWanderingGameInstance::RelayTruck(std::string* station) const
{
    const auto& book = haul_.Book();
    if (!sceneReady_ || !IsAntarcticTake() || !book.RequiredCount() || PlayerGround().x <= 0 ||
        book.Tracked() < 0 || book.Contracts()[book.Tracked()].Id != "lining_second" ||
        book.Destination(HaulTruck()).Site != "depot") return -1;

    const auto* depot = haul_.FindSite("depot");
    if (!depot) return -1;
    int best = -1;
    float bestDistance = 1.0e9f;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (!IsFleetTruck(i) || i == HaulTruck() || book.BayUsedSlots(i)) continue;
        const float fuel = truckFuel_[i];
        if (fuel >= 0 && fuel < vehicle_.FuelCapacity() * 0.2f) continue;
        const auto pos = convoy_.CurrentPose(i).Position;
        const float distance = glm::distance(pos, depot->Position);
        if (distance >= bestDistance) continue;
        for (const std::string_view id : {"garage", "depot", "rim_lift"})
        {
            const auto* site = haul_.FindSite(id);
            // Dispatch parking extends beyond the service circle.
            if (!site || glm::distance(pos, site->Position) > (id == "garage" ? 46.0f : site->Radius))
                continue;
            best = i;
            bestDistance = distance;
            if (station) *station = book.SiteName(id);
            break;
        }
    }
    return best;
}

int NextWanderingGameInstance::HaulTruck() const
{
    return ActiveTruck() >= 0 ? ActiveTruck() : playerTruckIdx_;
}

glm::vec3 NextWanderingGameInstance::PlayerGround() const
{
    return (mode_ == EMode::Drive && vehicle_.IsActive()) ? vehicle_.GroundPosition() : suitPlayer_.Position();
}

void NextWanderingGameInstance::FillHaulHud(NextWandering::FHaulHud& out)
{
    const bool driving = (mode_ == EMode::Drive && vehicle_.IsActive());
    haul_.BuildHud(out, HaulTruck(), PlayerGround(), driving, driving ? vehicle_.ForwardSpeedMs() : 0.0f,
                   kHaulMaxSpeedMs);
    if (driving && out.Workshop)
    {
        out.GarageLane = GarageLane(ActiveTruck()) + 1;
        out.ParkedInBay = InGarageBay(ActiveTruck());
    }
    if (!out.Landmark.empty())
    {
        auto& p = out.LandmarkPosition;
        p.y = levelIndex_.SampleGroundHeight(p.x, p.z);
    }
    if (driving && out.RequiredCount > 0 && slippingSeconds_ >= 2.0f)
    {
        const auto& drive = vehicle_.Drivetrain();
        out.RouteHint = !drive.Awd ? "持续打滑 · 按 Q 开启全轮驱动"
                        : !drive.DiffLock ? "持续打滑 · 按 1 切低挡，再按 X 锁差速"
                                         : "持续打滑 · 松油门，靠近锚点按住 F 绞收";
    }
    out.ShowMap = orbitalMap_.IsVisible();
    if (out.ShowMap && IsAntarcticTake())
    {
        for (auto& p : out.Route) p.y = levelIndex_.SampleGroundHeight(p.x, p.z, orbitalMap_.GroundY());
    }
    out.PlayerOnFoot = (mode_ == EMode::Foot);
    out.Trucks.clear();
    std::string relayStation;
    const int relay = RelayTruck(&relayStation);
    const int active = ActiveTruck();
    bool supportAvailable = false;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (!IsFleetTruck(i))
        {
            continue;
        }
        const bool live = (i == active);
        const glm::vec3 pos = live ? vehicle_.GroundPosition() : convoy_.CurrentPose(i).Position;
        const glm::quat rot = live ? vehicle_.BodyRotation() : convoy_.CurrentPose(i).Rotation;
        const glm::vec3 fwd = rot * glm::vec3(1.0f, 0.0f, 0.0f);
        NextWandering::FHaulHudTruck truck{};
        truck.Index = i;
        truck.Code = TruckCode(i);
        truck.Position = pos;
        truck.Heading = std::atan2(-fwd.z, fwd.x);
        truck.Player = (i == HaulTruck());
        truck.Active = live;
        const float capacity = std::max(1.0f, vehicle_.FuelCapacity());
        const float stored = static_cast<size_t>(i) < truckFuel_.size() ? truckFuel_[static_cast<size_t>(i)] : -1.0f;
        truck.FuelFraction = live ? vehicle_.FuelLiters() / capacity : (stored < 0.0f ? 1.0f : stored / capacity);
        truck.BayUsed = haul_.Book().BayUsedSlots(i);
        truck.BayCapacity = haul_.Book().BayCapacity(i);
        truck.BedName = haul_.Book().BedName(i);
        if (haul_.Book().BedSwapEnabled())
        {
            const auto setup = haul_.Book().Setup(i);
            const auto& book = haul_.Book();
            if (book.Expedition())
            {
                if (setup.Scout()) truck.ChassisLabel = "4X4 SCOUT";
                if (setup.Light()) truck.ChassisLabel = "6X6 LIGHT TRUCK";
                truck.Tyres = setup.TireName();
            }
            truck.Equipment = fmt::format("{} · 损坏 {:.0f}%", setup.EngineName(), book.Damage(i));
            if (setup.Service()) truck.Equipment += fmt::format(" · {}{}", book.Stock(i), setup.Repair() ? " 件" : " L");
        }
        if (NeedsSupport(i)) truck.Equipment = "待救援 · " + truck.Equipment;
        else if (i != active) supportAvailable = true;
        if (i == relay)
        {
            truck.RelayStation = relayStation;
            out.RouteHint = "M 接管西翼空车 " + truck.Code + " · 也可原车返回";
        }
        if (i == out.TargetTruck)
        {
            out.HasTarget = true;
            out.TargetName = truck.Code;
            out.TargetPosition = pos;
            out.TargetDistance = glm::length(glm::vec2(pos.x - out.PlayerPosition.x, pos.z - out.PlayerPosition.z));
            out.RouteHint = "按 M 定位车辆，按 Enter 接管";
        }
        out.Trucks.push_back(std::move(truck));
    }
    if (driving)
    {
        if (winch_.HasSupport()) out.RouteHint = "车队救援 · 按住 F 绞收 · G 脱钩";
        else if (NeedsSupport(active))
            out.RouteHint = fmt::format("{} · {}", vehicle_.Overturned() ? "翻覆" : "深陷",
                supportAvailable ? "M 换车靠近后按 T 支援，或 Esc 救援回库" : "F 绞收，或 Esc 菜单呼叫救援");
        else if (std::abs((vehicle_.BodyRotation() * glm::vec3(0,0,1)).y) > 0.52f)
            out.RouteHint = "侧倾过大 · 缓收油门，避免急转";
        else if (haul_.Book().Expedition() && !vehicle_.Setup().Scout() &&
                 (driftSeconds_ > (vehicle_.Setup().Light() ? 0.55f : 2.5f) || slippingSeconds_ > 1.f) &&
                 vehicle_.DominantSurface() == NextWandering::ESurfaceType::DeepSnow &&
                 !vehicle_.Drivetrain().DiffLock && vehicle_.Drivetrain().Gear != NextWandering::EGearMode::Reverse)
        {
            const auto& drive = vehicle_.Drivetrain();
            if (!drive.Awd) out.RouteHint = "深雪 · 按 Q 开启全轮驱动";
            else if (drive.Gear != NextWandering::EGearMode::Low) out.RouteHint = "积雪阻力大 · 切换低速挡，缓踩油门";
            else if (vehicle_.Setup().Repair() || slippingSeconds_ > 1.f || !vehicle_.Setup().Light())
                out.RouteHint = "按 X 锁差速 · 让抓地的车轮带车脱困";
            else out.RouteHint = "低速挡 · 顺着旧车辙稳住油门";
        }
        else if (exitSnowSeconds_ > 0.f && haul_.Book().Expedition() &&
                 vehicle_.DominantSurface() == NextWandering::ESurfaceType::PackedRoad &&
                 vehicle_.Drivetrain().Gear == NextWandering::EGearMode::Low)
            out.RouteHint = "已回硬路 · 升至自动挡，自动解锁差速器";
        else if (vehicle_.RutDepth() > 0.25f)
            out.RouteHint = !vehicle_.Drivetrain().Awd ? "车辙加深 · 收油 · Q 全驱 · 切低挡 · X 差速锁"
                : vehicle_.Drivetrain().Gear != NextWandering::EGearMode::Low ? "车辙加深 · 收油 · 切低挡 · X 差速锁"
                : !vehicle_.Drivetrain().DiffLock ? "车辙加深 · X 锁差速 · 缓踩油门" : "车辙加深 · 试着倒出或按住 F 绞收";
        else
        {
            for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
            {
                if (i == active || !IsFleetTruck(i) || !NeedsSupport(i)) continue;
                const float distance = glm::distance(vehicle_.GroundPosition(), convoy_.CurrentPose(i).Position);
                if (distance < 40.f)
                    out.RouteHint = fmt::format("{} 待救援 · {:.0f} m · 相距 10–26 m 停稳按 T", TruckCode(i), distance);
            }
        }
    }
    SemiHud(out);
}

std::optional<float> NextWanderingGameInstance::CameraObstacle(glm::vec3 origin, glm::vec3 direction,
                                                                 float maxDistance, int ignoredTruck)
{
    std::optional<float> distance;
    GetEngine().RayCast(origin, direction, [&](Assets::RayCastResult hit)
    {
        if (hit.Hit && hit.T >= 0.0f && hit.T <= maxDistance)
        {
            distance = hit.T;
        }
        return true;
    });
    // The trucks are ray-cast invisible (they are physics vehicles, not static collision), so the
    // camera arm tests them as boxes: chassis plus dump bed, ground to roof.
    const int active = ActiveTruck();
    const glm::vec3 truckHalf(config_.Vehicle.ChassisHalfExtent.x, 1.9f, config_.Vehicle.ChassisHalfExtent.z);
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (i == ignoredTruck) continue;
        const bool live = i == active;
        const glm::vec3 ground = live ? vehicle_.GroundPosition() : convoy_.CurrentPose(i).Position;
        const glm::quat rotation = live ? vehicle_.BodyRotation() : convoy_.CurrentPose(i).Rotation;
        const std::optional<float> hit =
            RayBoxDistance(origin, direction, ground + rotation * glm::vec3(0.0f, truckHalf.y, 0.0f),
                           rotation, truckHalf);
        if (hit && *hit <= maxDistance && (!distance || *hit < *distance))
        {
            distance = hit;
        }
    }
    return distance;
}

void NextWanderingGameInstance::ApplyDebugWarp(const std::string& siteId)
{
    // "#x,y,z>tx,ty,tz": the free camera at a SCAD point looking at another, from the film or the
    // free camera, so a script can frame any corner of the map for a screenshot.
    if (!siteId.empty() && siteId[0] == '#')
    {
        glm::vec3 eye(0.0f);
        glm::vec3 target(0.0f);
        const int read = std::sscanf(siteId.c_str() + 1, "%f,%f,%f>%f,%f,%f", &eye.x, &eye.y, &eye.z, &target.x,
                                     &target.y, &target.z);
        if (read < 6 || mode_ == EMode::Drive || mode_ == EMode::Foot)
        {
            SPDLOG_WARN("[NextWandering] nw.debugWarp '{}': needs '#x,y,z>tx,ty,tz' from the film or the free camera",
                        siteId);
            return;
        }
        const auto toEngine = [](const glm::vec3& p) { return glm::vec3(p.x, p.z, -p.y); };
        NextWandering::FCameraSample cam = activeCamera_;
        cam.Position = toEngine(eye);
        cam.Rotation =
            glm::quatLookAtRH(glm::normalize(toEngine(target) - cam.Position), glm::vec3(0.0f, 1.0f, 0.0f));
        cam.FovDeg = 55.0f;
        freeCam_.SyncFromSample(cam);
        cameraHandoff_.Cancel();
        activeCamera_ = cam;
        mode_ = EMode::FreeCam;
        return;
    }
    if (mode_ == EMode::Foot && ActiveTruck() >= 0 && (siteId == "cab" || siteId == "bay"))
    {
        const auto setup = haul_.Book().Setup(ActiveTruck());
        auto local = setup.CabStep();
        local.z += 0.38f;
        if (siteId == "bay") local = glm::vec3(setup.ParcelX() - 0.75f, 0, 0);
        auto pos = vehicle_.RenderGroundPosition() + vehicle_.RenderBodyRotation() * local;
        pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, pos.y);
        const auto back = vehicle_.RenderBodyRotation() * glm::vec3(-1, 0, 0);
        suitPlayer_.Despawn();
        suitPlayer_.Spawn(GetEngine().GetPhysicsEngine(), pos, std::atan2(back.x, back.z));
        cameraHandoff_.Cancel();
        return;
    }
    if ((siteId == "S04" || siteId == "S05") && haul_.Book().Semi() >= 0 && !haul_.Book().Towing(ActiveTruck()))
    {
        const int i = siteId == "S05";
        const auto& rig = semis_[i];
        const auto p = rig.Pos + rig.Rot * glm::vec3(12.4f + 2.7f * i, 0, 0);
        const auto dir = rig.Rot * glm::vec3(1, 0, 0);
        ApplyDebugWarp(fmt::format("@{},{},{}", p.x, -p.z, glm::degrees(std::atan2(-dir.z, dir.x))));
        return;
    }
    // "@x,y[,heading]": the truck to a map point (SCAD x east, y north; heading in degrees
    // counter-clockwise from east), for scripted drives and walks over a given stretch.
    if (!siteId.empty() && siteId[0] == '@')
    {
        float sx = 0.0f;
        float sy = 0.0f;
        float heading = 0.0f;
        float roll = 0.f;
        const int read = std::sscanf(siteId.c_str() + 1, "%f,%f,%f,%f", &sx, &sy, &heading, &roll);
        if (read < 2 || (mode_ != EMode::Foot && (mode_ != EMode::Drive || !vehicle_.IsActive())))
        {
            SPDLOG_WARN("[NextWandering] nw.debugWarp '{}': needs '@x,y[,heading]' while driving or walking", siteId);
            return;
        }
        glm::vec3 pos(sx, 0.0f, -sy);
        pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, 0.0f);
        if (mode_ == EMode::Foot)
        {
            suitPlayer_.Spawn(GetEngine().GetPhysicsEngine(), pos, glm::radians(heading - 90.0f));
            cameraHandoff_.Cancel();
            return;
        }
        ReleaseWinch();
        vehicle_.Recover(GetEngine().GetPhysicsEngine(), pos,
                         glm::angleAxis(glm::radians(heading), glm::vec3(0.0f, 1.0f, 0.0f)) *
                         glm::angleAxis(glm::radians(std::isfinite(roll) ? roll : 0.f), glm::vec3(1,0,0)));
        MoveSemi();
        haul_.ResetShockTracking();
        vehicleCamera_.Reset(vehicle_);
        cameraHandoff_.Cancel();
        PushToast(fmt::format("[debug] 传送到 ({:.0f}, {:.0f})", sx, sy));
        return;
    }
    const NextWandering::FSiteMarker* site = haul_.FindSite(siteId);
    if (!site)
    {
        SPDLOG_WARN("[NextWandering] nw.debugWarp: no site '{}'", siteId);
        PushToast(fmt::format("[debug] 没有站点 '{}'", siteId));
        return;
    }
    const std::string name = haul_.Book().SiteName(siteId);
    const glm::vec3 fwd = site->Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 right = site->Rotation * glm::vec3(0.0f, 0.0f, 1.0f);
    NextPhysics* physics = GetEngine().GetPhysicsEngine();
    if (mode_ == EMode::Drive && vehicle_.IsActive())
    {
        glm::vec3 pos = site->Position;
        if (haul_.Book().Expedition() && (siteId == "breakdown" || siteId == "stranded"))
            pos -= fwd * 11.f;
        if (siteId == haul_.Book().GarageSite() && haul_.Book().BedSwapEnabled())
            pos = GaragePose(ActiveTruck()).Position;
        pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, pos.y);
        ReleaseWinch();
        vehicle_.Recover(physics, pos, site->Rotation);
        MoveSemi();
        haul_.ResetShockTracking();
        vehicleCamera_.Reset(vehicle_);
        cameraHandoff_.Cancel();
    }
    else if (mode_ == EMode::Foot)
    {
        glm::vec3 pos = site->Position - right * (site->Radius * 0.5f);
        if (const auto* door = haul_.FootSiteAt(site->Position); door && door->Id == siteId)
            pos = haul_.DoorPosition(*door) - fwd * 0.58f;
        pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, pos.y);
        suitPlayer_.Despawn();
        suitPlayer_.Spawn(physics, pos, std::atan2(-fwd.x, -fwd.z));
        cameraHandoff_.Cancel();
    }
    else
    {
        // From the film: a high view from the site's local north, looking across it to the south
        // (towards the gully at the west bridge), for screenshots.
        NextWandering::FCameraSample cam = activeCamera_;
        const glm::vec3 focus = site->Position + right * (site->Radius * 1.2f) + glm::vec3(0.0f, 2.0f, 0.0f);
        cam.Position = site->Position - right * (site->Radius * 2.4f) - fwd * (site->Radius * 0.7f) +
                       glm::vec3(0.0f, site->Radius * 1.9f, 0.0f);
        cam.Rotation = glm::quatLookAtRH(glm::normalize(focus - cam.Position), glm::vec3(0.0f, 1.0f, 0.0f));
        cam.FovDeg = 55.0f;
        freeCam_.SyncFromSample(cam);
        cameraHandoff_.Cancel();
        activeCamera_ = cam;
        mode_ = EMode::FreeCam;
    }
    PushToast(fmt::format("[debug] 传送到 {}", name));
}

void NextWanderingGameInstance::UpdateShotStageVisuals(float shotTime, float dt)
{
    Assets::Scene& scene = GetEngine().GetScene();
    const bool inShot = (mode_ == EMode::Shot);
    using namespace NextWandering::ShotStages;
    if (inShot != weatherWasInShot_)
    {
        handoffFog_ = NextWandering::FHeightFog::Read(scene.GetEnvSettings());
        handoffSnowStrength_ = snowfall_.Strength;
        weatherHandoffSeconds_ = kWeatherHandoffSeconds;
        weatherWasInShot_ = inShot;
    }
    weatherHandoffSeconds_ = std::max(0.0f, weatherHandoffSeconds_ - dt);
    const auto rendererType = GetEngine().GetRenderer().CurrentLogicRendererType();
    const bool useLocalClouds = volumetricClouds_ && GetEngine().GetUserSettings().AtmosphereEnable &&
        Vulkan::HasAll(Vulkan::GetRendererContract(rendererType).outputs,
                       Vulkan::ERenderOutput::Color | Vulkan::ERenderOutput::Depth);
    if (IsAntarcticTake())
    {
        UpdateAntarcticStageVisuals(shotTime, inShot, useLocalClouds);
        return;
    }
    const bool showGround = !inShot || shotTime < kEarthSwap;
    const bool showEarth = inShot && shotTime >= kEarthSwap;
    const bool showStation = inShot && shotTime >= kStationVisible;
    const bool rebaseOrbit = showStation && !orbitLayers_.empty() && stationOrigin_ != glm::vec3(0.0f);
    const glm::vec3 orbitOrigin = rebaseOrbit ? stationOrigin_ : glm::vec3(0.0f);
    if (rebaseOrbit != orbitRebased_)
    {
        // Keep the render camera, planet surface, and cloud centre in the same origin.
        orbitRebased_ = rebaseOrbit;
        for (const auto& [node, authoredTranslation] : orbitLayers_)
        {
            node->SetTranslation(authoredTranslation - orbitOrigin);
        }
        GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
    }

    NextWandering::FShotSkyInputs sky{};
    sky.CloudTime = inShot ? shotTime : shotClock_.DecorTime();
    shotPlasma_ = {};
    if (showGround && levelIndex_.NozzleNode && shotTime >= kNozzlePilotIn)
    {
        sky.NozzleIgnition = glm::smoothstep(kNozzleIgnitionIn, kNozzleIgnitionFull, shotTime);
        shotPlasma_ = {
            .Origin = levelIndex_.NozzleNode->WorldTranslation() + glm::vec3(0.0f, 20.0f, 0.0f),
            .Time = sky.CloudTime,
            .Ignition = sky.NozzleIgnition,
            .Field = NextWandering::EPlasmaField::Ignition,
        };
    }
    if (showEarth && levelIndex_.EarthArcNode)
    {
        shotPlasma_ = {
            .Origin = levelIndex_.EarthArcNode->WorldTranslation(),
            .PlanetRadius = levelIndex_.EarthRadius,
            .Time = shotTime,
            .Field = NextWandering::EPlasmaField::Orbital,
        };
    }
    if (useLocalClouds && showGround)
    {
        sky.CloudDeck = levelIndex_.CloudRingNode.get();
        sky.NozzleClouds = levelIndex_.NozzleCloudsNode.get();
    }
    if (useLocalClouds && showEarth && levelIndex_.EarthSurfaceNode)
    {
        const Assets::Node& globe = *levelIndex_.EarthSurfaceNode;
        sky.PlanetCenter = globe.WorldTranslation();
        sky.PlanetRadius = levelIndex_.EarthSurfaceRadius * glm::length(glm::vec3(globe.WorldTransform()[1]));
    }
    sky.HasSpaceSun = levelIndex_.HasSpaceSun;
    sky.SpaceSunDirection = levelIndex_.SpaceSunDirection;
    if (levelIndex_.SunNode)
    {
        // Aim the deep-space light along the camera's line of sight to the visible sun sphere, not
        // from the Earth's centre: the renderer adds an analytic sun disk to the sky in the light
        // direction, which then sits on the sphere (hidden behind the Earth with it, emerging at
        // the limb with it) instead of showing as a second sun a second early.
        const glm::vec3 toSun = levelIndex_.SunNode->WorldTranslation() - (activeCamera_.Position - orbitOrigin);
        if (glm::length(toSun) > 1.0f)
        {
            sky.HasSpaceSun = true;
            sky.SpaceSunDirection = glm::normalize(toSun);
        }
    }
    sky.HasStationAxis = levelIndex_.HasStationAxis;
    sky.StationAxis = levelIndex_.StationAxis;
    // Only the aerial establishing shot is above the gameplay fog bank.
    const bool aerial = prologue_.Active && prologue_.Shot == 0;
    const bool gameplay = !aerial && (mode_ == EMode::Foot || mode_ == EMode::Drive);
    NextWandering::FAtmosphere::ApplyForShot(scene, config_.Atmosphere, shotTime, inShot, sky, gameplay, cinemaGrade_);
    if (aerial)
    {
        // Keep the engine crown visible above a lower, thinner cloud deck for the wide shot.
        auto& atmosphere = scene.GetEnvSettings().Atmosphere;
        atmosphere.LocalClouds[0].Center.y -= 235.0f;
        atmosphere.LocalClouds[0].Extinction *= 0.42f;
        atmosphere.LocalClouds[1].Extinction = 0.0f;
        // Carry the valley haze up to the distant ridgeline.
        atmosphere.FogHeightFalloff *= 0.65f;
    }
    {
        auto& userSettings = GetEngine().GetUserSettings();
        const NextWandering::FExposureDirector expDir =
            NextWandering::FAtmosphere::ComputeExposureDirector(shotTime, inShot);
        userSettings.AutoExposureMinEV = expDir.MinEV;
        userSettings.AutoExposureMaxEV = expDir.MaxEV;
        userSettings.AutoExposureCompensationEV = expDir.CompensationEV;
    }
    if (weatherHandoffSeconds_ > 0.0f)
    {
        const float weight = 1.0f - glm::smoothstep(0.0f, kWeatherHandoffSeconds, weatherHandoffSeconds_);
        handoffFog_.BlendInto(scene.GetEnvSettings(), weight);
    }
    if (!inShot && (orbitalMap_.IsVisible() || review_.Open()))
    {
        // From a kilometre up the roaming haze would grey the whole basin out: thin it while the map is up.
        const float clear = review_.Open() ? 0.80f : glm::smoothstep(0.0f, 0.8f, orbitalMap_.Progress());
        Assets::EnvironmentSetting& env = scene.GetEnvSettings();
        env.Atmosphere.FogDensity *= 1.0f - 0.8f * clear;
        env.Atmosphere.FogMaxOpacity *= 1.0f - 0.55f * clear;
        env.ColorGrading.VignetteScale *= 1.0f - clear;
    }

    // Pure f(shotTime) layer visibility. One continuous camera: the ground layer (mine, industry,
    // engine city, cloud ring, nozzle) gives way to the Earth layer inside the plasma white-out,
    // and the Earth stays up to the end, shrinking behind the station like in the reference.
    const bool showGroundPlumes = !inShot || shotTime < kGroundPlumeEnd;
    const bool showMeshDeck = showGround && !sky.CloudDeck;
    const bool showMeshNozzleClouds = showGround && !sky.NozzleClouds;
    const bool showMeshEarthClouds = showEarth && sky.PlanetRadius <= 0.0f;
    const bool showSun = inShot && shotTime >= kSunVisible;
    const bool showStars = inShot && shotTime >= kStarsVisible;
    const bool showLimb = inShot && shotTime >= kLimbVisible;
    constexpr uint32_t meshDeckBit = 2u;
    constexpr uint32_t meshNozzleCloudsBit = 256u;
    constexpr uint32_t meshEarthCloudsBit = 512u;
    const uint32_t stageMask = (showGround ? 1u : 0u) | (showMeshDeck ? meshDeckBit : 0u) | (showEarth ? 4u : 0u) |
                               (showStation ? 8u : 0u) | (showGroundPlumes ? 16u : 0u) | (showSun ? 32u : 0u) |
                               (showStars ? 64u : 0u) | (showLimb ? 128u : 0u) |
                               (showMeshNozzleClouds ? meshNozzleCloudsBit : 0u) |
                               (showMeshEarthClouds ? meshEarthCloudsBit : 0u);
    if (stageMask != lastStageMask_)
    {
        if ((stageMask ^ lastStageMask_) & (meshDeckBit | meshNozzleCloudsBit | meshEarthCloudsBit))
        {
            GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
        }
        lastStageMask_ = stageMask;
        for (const std::shared_ptr<Assets::Node>& gnode : levelIndex_.GroundStageNodes)
        {
            Assets::NodeUtils::SetVisible(gnode, showGround);
        }
        // Hide the ground engine's wide thick plume once inside the nozzle/cloud climb (t >= 25s)
        // so we_mega_nozzle's crisp 12-spoke interior and slender central beam are never washed out.
        if (!showGroundPlumes)
        {
            for (const NextWandering::FPlumeNode& pl : levelIndex_.Plumes)
            {
                if (pl.Node)
                {
                    Assets::NodeUtils::SetVisibleRecursive(pl.Node, false);
                }
            }
        }
        if (levelIndex_.CloudRingNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.CloudRingNode, showMeshDeck);
        }
        if (levelIndex_.NozzleNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.NozzleNode, showGround);
        }
        if (levelIndex_.NozzleCloudsNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.NozzleCloudsNode, showMeshNozzleClouds);
        }
        const std::pair<const std::shared_ptr<Assets::Node>*, bool> spaceLayers[] = {
            {&levelIndex_.EarthArcNode, showEarth},   {&levelIndex_.EarthLimbNode, showLimb},
            {&levelIndex_.SunNode, showSun},          {&levelIndex_.StarsNode, showStars},
            {&levelIndex_.StationHeroNode, showStation},
        };
        for (const auto& [layerNode, visible] : spaceLayers)
        {
            if (*layerNode)
            {
                Assets::NodeUtils::SetVisibleRecursive(*layerNode, visible);
            }
        }
        if (levelIndex_.EarthCloudsNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.EarthCloudsNode, showMeshEarthClouds);
        }
        scene.MarkDirty();
    }
    if (levelIndex_.EarthLimbNode && showLimb && levelIndex_.EarthLimbNode->GetParent() == nullptr)
    {
        // The limb ring is a flat annulus through the Earth's centre, which only matches the
        // planet's silhouette from far away. Slide it towards the camera onto the tangent circle
        // and shrink it to that circle's radius, so the atmosphere rim hugs the visible edge at any
        // distance (reference 38-40 s, when the camera is still only a few radii out).
        const glm::vec3 centre = levelIndex_.EarthLimbBaseTranslation;
        const glm::vec3 toCamera = activeCamera_.Position - centre;
        const float distance = glm::length(toCamera);
        const float radius = levelIndex_.EarthRadius;
        if (distance > radius * 1.02f)
        {
            const float k = radius / distance;
            levelIndex_.EarthLimbNode->SetTranslation((centre - orbitOrigin) + (toCamera / distance) * (radius * k));
            levelIndex_.EarthLimbNode->SetScale(levelIndex_.EarthLimbBaseScale * std::sqrt(1.0f - k * k));
            levelIndex_.EarthLimbNode->RecalcTransform(true);
        }
    }
}

void NextWanderingGameInstance::UpdateSnowfall(float shotTime, float dt, bool resetMotion)
{
    using namespace NextWandering::ShotStages;
    const bool inShot = mode_ == EMode::Shot;
    const bool driving = mode_ == EMode::Drive && vehicle_.IsActive();
    const bool inCab = driving && !prologue_.Active && vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab;
    const glm::vec3 eye = activeCamera_.Position;
    const float ground = levelIndex_.SampleGroundHeight(eye.x, eye.z);
    const float lowAltitude = 1.0f - glm::smoothstep(70.0f, 160.0f, eye.y - ground);
    const float opening = 1.0f - glm::smoothstep(2.4f, 4.6f, shotTime);
    const float pit = glm::smoothstep(9.5f, 13.0f, shotTime) *
        (1.0f - glm::smoothstep(16.0f, kIndustryHazeIn, shotTime));
    const float shotFade = 1.0f - glm::smoothstep(kIndustryHazeIn, kCloudWhiteoutIn, shotTime);
    const bool antarctic = IsAntarcticTake();
    float localSnow = 0.78f;
    if (!inShot && haul_.Book().Expedition())
    {
        const glm::vec2 position(eye.x, -eye.z);
        const float valley = 1.f - glm::smoothstep(55.f, 115.f, glm::distance(position, glm::vec2(397.f, -168.f)));
        const float shelter = 1.f - glm::smoothstep(24.f, 82.f, glm::distance(position, glm::vec2(-182.f, -334.f)));
        localSnow += valley * (0.16f + 0.06f * std::sin(snowfall_.Time * 0.82f)) - shelter * 0.31f;
    }
    const float target = !inShot ? localSnow
        : antarctic ? NextWandering::Antarctic::SnowTarget(shotTime)
                    : (0.63f + 0.37f * std::max(opening, pit)) * shotFade;
    const float shotSnowEnd = antarctic ? 28.5f : kCloudWhiteoutIn;
    const float handoff = glm::smoothstep(0.0f, kWeatherHandoffSeconds, weatherHandoffSeconds_);
    snowfall_.Strength = snowEnabled_ ? glm::mix(target * lowAltitude, handoffSnowStrength_, handoff) *
        (lowAltitude > 0.0f && (!inShot || shotTime < shotSnowEnd) ? 1.0f : 0.0f) : 0.0f;

    const float nextTime = inShot ? shotTime : snowfall_.Time + dt;
    const float elapsed = nextTime - snowfall_.Time;
    const bool continuous = !resetMotion && elapsed > 0.0f && elapsed <= dt + 0.001f;
    float shutter = inShot ? GetEngine().GetUserSettings().MotionBlurShutterMs * 0.001f :
        (inCab ? 0.009f : 0.015f);
    if (prologue_.Active)
    {
        // Keep the gameplay flake sizes in world space. A longer lens magnifies
        // their screen velocity, so shorten the exposure by the projection ratio.
        const float chase = glm::radians(NextWandering::FVehicleCamera::chaseFovDeg);
        shutter *= std::tan(glm::radians(activeCamera_.FovDeg) * 0.5f) / std::tan(chase * 0.5f);
    }
    snowfall_.Time = nextTime;
    snowfall_.FrameSeconds = continuous ? elapsed : 0.0f;
    snowfall_.ShutterScale = continuous ? std::min(3.0f, shutter / elapsed) : 0.0f;

    snowfall_.HasTruck = driving;
    snowfall_.WheelSprayStrength = 0.0f;
    snowfall_.TruckSpeedMs = 0.0f;
    snowfall_.WheelSlip = 0.0f;
    snowfall_.BrakeLight = 0.0f;
    snowfall_.WheelEmitters.fill(0u);
    sprayLooks_.fill(NextWandering::ESprayLook::None);
    if (driving)
    {
        snowfall_.TruckGround = vehicle_.RenderGroundPosition();
        snowfall_.TruckRotation = vehicle_.RenderBodyRotation();
        float slipSum = 0.0f;
        for (float s : vehicle_.WheelSlips())
        {
            slipSum += std::clamp(std::abs(s), 0.0f, 1.0f);
        }
        const float avgSlip = slipSum / static_cast<float>(vehicle_.Setup().Wheels());
        const float speed = vehicle_.ForwardSpeedMs();
        snowfall_.TruckSpeedMs = speed;
        snowfall_.WheelSlip = avgSlip;
        snowfall_.BrakeLight = (keyBack_ || brake_ > 0.f || vehicle_.HandbrakeActive()) ? 1.0f : 0.35f;

        // Each wheel throws what it rolls on: powder, deep-snow clods, mud, gravel dust, road mist.
        const glm::quat toTruck = glm::conjugate(snowfall_.TruckRotation);
        const auto& contacts = vehicle_.Telemetry().wheelGround;
        float strongest = 0.0f;
        for (size_t i = 0; i < snowfall_.WheelEmitters.size() && i < contacts.size() &&
                           i < static_cast<size_t>(vehicle_.Setup().Wheels()); ++i)
        {
            const bool contact = !contacts[i].Body.IsInvalid() && vehicle_.WheelContacts()[i];
            const NextWandering::ESurfaceType surface = vehicle_.WheelSurfaces()[i];
            const NextWandering::EGroundFinish finish = wheelTracks_.FinishUnder(contacts[i], surface);
            const float slip = std::clamp(std::abs(vehicle_.WheelSlips()[i]), 0.0f, 1.0f);
            const float intensity = NextWandering::SprayIntensity(finish, speed, slip, vehicle_.WheelRuts()[i], contact);
            const glm::vec3 local = toTruck * (contacts[i].Position - snowfall_.TruckGround);
            const NextWandering::ESprayLook look = NextWandering::GroundFinishFx(finish).Spray;
            snowfall_.WheelEmitters[i] = NextWandering::PackSprayEmitter(look, intensity, slip, {local.x, local.z});
            if (intensity > 0.0f)
            {
                sprayLooks_[i] = look;
            }
            strongest = std::max(strongest, intensity);
        }
        snowfall_.WheelSprayStrength = (wheelSprayEnabled_ && lowAltitude > 0.0f) ? strongest : 0.0f;
    }
    else if (snowfall_.Strength > 0.0f)
    {
        float distance = 0.0f;
        const int truck = convoy_.FindNearestTransporter(eye, 42.0f, distance);
        if (truck >= 0)
        {
            const auto pose = convoy_.CurrentPose(truck);
            snowfall_.HasTruck = true;
            snowfall_.TruckGround = pose.Position;
            snowfall_.TruckRotation = pose.Rotation;
            const auto* rig = convoy_.GetTransporter(truck);
            const bool rolling = rig != nullptr && rig->CruiseSpeed > 0.5f &&
                !convoy_.IsParked(truck) &&
                pose.DistanceTraveled < NextWandering::FConvoySystem::kMaxTravelMeters - 0.1f;
            if (wheelSprayEnabled_ && rolling)
            {
                const float speed = rig->CruiseSpeed;
                snowfall_.TruckSpeedMs = speed;
                snowfall_.WheelSlip = 0.18f;
                snowfall_.BrakeLight = 0.30f;
                // Scripted convoy trucks use the 8x8 layout and the finish under the truck's centre.
                const auto finish = wheelTracks_.FinishAtWorld({pose.Position.x, pose.Position.z},
                                                               NextWandering::ESurfaceType::PackedRoad);
                const float intensity = NextWandering::SprayIntensity(finish, speed, 0.18f, 0.0f, true) * lowAltitude;
                constexpr std::array<float, 4> axleX{3.80f, 1.55f, -1.55f, -3.80f};
                for (size_t i = 0; i < snowfall_.WheelEmitters.size(); ++i)
                {
                    snowfall_.WheelEmitters[i] = NextWandering::PackSprayEmitter(
                        NextWandering::GroundFinishFx(finish).Spray, intensity, 0.18f,
                        {axleX[i / 2], (i % 2 == 0) ? -1.55f : 1.55f});
                }
                snowfall_.WheelSprayStrength = intensity;
            }
        }
    }
}

void NextWanderingGameInstance::UpdateShotMusic(bool playing)
{
    NextAudio* audio = GetEngine().GetAudio();
    if (!audio || shotMusicPath_.empty())
    {
        return;
    }
    if (!playing)
    {
        audio->PauseSound(shotMusicPath_, true);
        return;
    }
    if (!audio->SyncSound(shotMusicPath_, shotClock_.ShotTime(), 0.8f))
    {
        SPDLOG_WARN("[NextWandering] could not play long-take music '{}'", shotMusicPath_);
        audio->PauseSound(shotMusicPath_, true);
        shotMusicPath_.clear();
    }
}

bool NextWanderingGameInstance::IsShotPlaying() const
{
    return sceneReady_ && mode_ == EMode::Shot && cameraRail_.HasKeys() &&
        !shotClock_.IsPaused() && !shotClock_.HasForcedTime();
}

uint32_t NextWanderingGameInstance::GetFrameRateLimit() const
{
    return (lock24fps_ && IsShotPlaying()) ? 24 : 0;
}

void NextWanderingGameInstance::UpdateMenuScene(float dt)
{
    snowfall_.Time += dt;
    const float t = snowfall_.Time;
    const float gust = 0.5f + 0.3f * std::sin(t * 0.74f) + 0.2f * std::sin(t * 1.69f);
    snowfall_.FrameSeconds = dt;
    snowfall_.Strength = snowEnabled_ ? 0.9f + 0.35f * gust : 0.f;
    snowfall_.ShutterScale = dt > 0.f ? std::min(3.f, 0.017f / dt) : 0.f;
    snowfall_.Blizzard = 1.f;
    snowfall_.HasTruck = true;
    snowfall_.TruckGround = menuTruck;

    auto& air = GetEngine().GetScene().GetEnvSettings().Atmosphere;
    air.FogWindTime = t;
    air.GroundBlizzardStrength = snowEnabled_ ? 0.8f + gust * 0.2f : 0.f;
    air.LocalClouds[0] = {
        .Center = {-29.f, 0.3f, -3.f},
        .OuterRadius = 34.f,
        .HalfHeight = 2.1f,
        .EdgeWidth = 10.f,
        .Extinction = 0.065f + 0.06f * gust,
        .NoiseOffset = glm::vec3(-0.28f * t, 2.5f, 0.09f * t),
        .NoiseScale = 0.16f,
    };

    activeCamera_.Position = {15.7f, 1.32f, 9.0f};
    const glm::vec3 target(-0.3f, 2.30f, 2.95f);
    const glm::vec3 forward = glm::normalize(target - activeCamera_.Position);
    const auto shake = NextWandering::FCameraShake::EvaluateHandheld(t, GetEngine().GetOptions().ReferenceMode ? 0.f : cameraShake_);
    activeCamera_.Rotation = shake.ApplyToRotation(glm::quatLookAtRH(forward, glm::vec3(0, 1, 0)));
    activeCamera_.FovDeg = 29.5f;
    const glm::vec3 feet = menuTruck + glm::vec3(3.12f, 0.56f, 2.32f);
    // Focus between the door and grille. Keep the focal plane independent of hand tremor.
    const glm::vec3 cab = menuTruck + glm::vec3(4.55f, 1.9f, 1.60f);
    activeCamera_.FocalDistance = glm::dot(cab - activeCamera_.Position, forward);
    activeCamera_.Aperture = 0.20f;
    suitPlayer_.PoseMenuDriver(t, dt, activeCamera_.Position, feet);
    UpdateVehicleAo();
}

void NextWanderingGameInstance::UpdateVehicleAo()
{
    vehicleAo_.Strength = vehicleAoStrength_;
    vehicleAo_.Occluders.clear();
    if (vehicleAoStrength_ <= 0.001f || (!sceneReady_ && !menuLive_))
    {
        return;
    }

    const glm::vec3 camPos = (break_ == EBreak::Workshop) ? GarageCamera().Position : activeCamera_.Position;
    constexpr float maxDistSq =
        NextWandering::FVehicleAoState::kMaxCullDistance * NextWandering::FVehicleAoState::kMaxCullDistance;

    auto isNodeVisible = [](const Assets::Node* node) -> bool
    {
        if (!node)
        {
            return false;
        }
        for (const Assets::Node* cur = node; cur != nullptr; cur = cur->GetParent())
        {
            if (const auto* render = cur->GetComponent<Runtime::RenderComponent>(); render && !render->GetVisible())
            {
                return false;
            }
        }
        return true;
    };

    auto tryAdd = [&](NextWandering::EVehicleOccluderKind kind, const Assets::Node* anchor,
                      float wheelbaseOverride = 0.0f)
    {
        if (!isNodeVisible(anchor))
        {
            return;
        }
        const glm::vec3 pos = anchor->WorldTranslation();
        const glm::vec3 d = pos - camPos;
        if (glm::dot(d, d) > maxDistSq)
        {
            return;
        }
        vehicleAo_.Occluders.push_back(
            NextWandering::MakeVehicleOccluder(kind, pos, anchor->WorldRotation(), wheelbaseOverride));
    };

    for (const NextWandering::FTransporterNodeSet& rig : levelIndex_.Transporters)
    {
        const Assets::Node* anchor = rig.Chassis ? rig.Chassis.get() : rig.Root.get();
        if (!anchor)
        {
            continue;
        }
        NextWandering::EVehicleOccluderKind kind = NextWandering::EVehicleOccluderKind::HeavyTransporter;
        if ((rig.Chassis && rig.Chassis->GetName() == "we_scout_body") || rig.Wheels.size() == 4)
        {
            kind = NextWandering::EVehicleOccluderKind::Scout;
        }
        else if ((rig.Chassis && rig.Chassis->GetName() == "we_light_body") || rig.Wheels.size() == 6)
        {
            kind = NextWandering::EVehicleOccluderKind::LightTruck;
        }
        tryAdd(kind, anchor);
    }

    for (size_t i = 0; i < levelIndex_.Semi.size(); ++i)
    {
        const auto& semiRig = levelIndex_.Semi[i];
        if (!semiRig.Root)
        {
            continue;
        }
        const auto kind = i == 0 ? NextWandering::EVehicleOccluderKind::SemiS04
                                 : NextWandering::EVehicleOccluderKind::SemiS05;
        tryAdd(kind, semiRig.Root.get());
    }

    for (size_t i = 0; i < motion_.VehicleCount(); ++i)
    {
        const auto& node = motion_.VehicleNode(i);
        if (!node)
        {
            continue;
        }
        tryAdd(NextWandering::EVehicleOccluderKind::SceneVehicle, node.get(), motion_.VehicleWheelbase(i));
    }

    if (vehicleAo_.Occluders.size() > NextWandering::FVehicleAoState::kMaxOccluders)
    {
        std::nth_element(
            vehicleAo_.Occluders.begin(),
            vehicleAo_.Occluders.begin() + NextWandering::FVehicleAoState::kMaxOccluders,
            vehicleAo_.Occluders.end(),
            [camPos](const NextWandering::FVehicleOccluder& a, const NextWandering::FVehicleOccluder& b)
            {
                const glm::vec3 da = glm::vec3(a.BellyCenterAndRadius) - camPos;
                const glm::vec3 db = glm::vec3(b.BellyCenterAndRadius) - camPos;
                return glm::dot(da, da) < glm::dot(db, db);
            });
        vehicleAo_.Occluders.resize(NextWandering::FVehicleAoState::kMaxOccluders);
    }
}
void NextWanderingGameInstance::OnTick(double deltaSeconds)
{
    PollController(static_cast<float>(std::min(deltaSeconds, 0.1)));
    UpdateDriveMouseMode();
    UpdateSoundscape(static_cast<float>(deltaSeconds));
    const bool menuFailed = menuPending_ && !GetEngine().GetSceneLoadError().empty();
    if (menuFailed) menuPending_ = false;
    // Scene commit precedes pipeline warmup and texture uploads. Release on failure too. The card then
    // holds its minimum time, fades, and lifts its black off the title scene before handing over input.
    if (startupSplash_ && (menuFailed || (menuLive_ && GetEngine().IsSceneReady())))
    {
        const char* full = SDL_getenv("NW_FULL_SPLASH");
        NextWandering::FWanderingHud::SplashReady(menuFailed ||
            (GetEngine().GetOptions().AgentValidation && !(full && full[0] == '1')));
        if (NextWandering::FWanderingHud::SplashFinished())
        {
            startupSplash_ = false;
            if (auto* ui = Modules::NextUI::Get(GetEngine())) ui->SetStartupOverlay(nullptr);
        }
    }
    if (menuLive_) UpdateMenuScene(static_cast<float>(std::min(deltaSeconds, 0.1)));
    if (loadingTake_)
    {
        if (!GetEngine().GetSceneLoadError().empty())
        {
            loadingTake_ = false;
            if (startShift_) SetBreak(EBreak::LoadError);
            if (!takeRequested_)
            {
                takeId_.clear();
            }
        }
        return;
    }

    if (break_ == EBreak::Workshop) SlideGarageCamera(static_cast<float>(deltaSeconds));
    if (break_ != EBreak::None)
    {
        UpdateVehicleAo();
        return;
    }
    if (CanPause() && (GetEngine().GetOptions().AgentValidation ? testFocusLost_ : SDL_GetKeyboardFocus() == nullptr))
    {
        SetBreak(EBreak::Menu);
        return;
    }
    if (!NextWandering::northSample && takeRequested_)
    {
        takeRequested_ = false;
        if (!takeId_.empty() && (!sceneReady_ || takeId_ != config_.TakeId()))
        {
            const int take = config_.FindTake(takeId_);
            if (take >= 0)
            {
                LoadTake(take, {}, workLive_);
                return;
            }
            PushToast(fmt::format("没有镜头 '{}'", takeId_));
        }
        takeId_ = sceneReady_ ? config_.TakeId() : std::string{};
    }
    if (!sceneReady_)
    {
        return;
    }

    const float dt = static_cast<float>(std::min(deltaSeconds, 0.1));
    std::string reloadPath;
    saveNotice_ = std::max(0.0f, saveNotice_ - dt);
    if (!NextWandering::northSample && liveWatcher_.Tick(dt, reloadPath))
    {
        if (workLive_ && !SaveWork(true)) return;
        SPDLOG_INFO("[NextWandering] live SCAD change detected; rebuilding '{}'", reloadPath);
        UpdateShotMusic(false);
        GetEngine().RequestLoadScene({.filename = reloadPath});
        return;
    }
    if (review_.Open())
    {
        TickReview(dt);
        return;
    }
    const bool warped = access_.truck < 0 && hand_.action == EHandAction::Idle && !NextWandering::northSample && hasPendingWarp_;
    if (warped)
    {
        hasPendingWarp_ = false;
        ApplyDebugWarp(pendingWarp_);
    }

    cinemaInputAge_ += dt;
    const bool frozen = (mode_ != EMode::Shot);
    const float timeBeforeTick = shotClock_.ShotTime();
    shotClock_.Tick(dt, frozen);
    const float shotTime = shotClock_.ShotTime();
    auto& view = GetEngine().GetRenderer().PrimaryView();
    const bool playingShot = IsShotPlaying();
    UpdateShotMusic(playingShot);
    using namespace NextWandering::ShotStages;
    const float earthSwap = EarthSwapTime();
    const bool swappedEarth = (previousShotTime_ < earthSwap) != (shotTime < earthSwap);
    const bool shotCut = !frozen && (timeBeforeTick != previousShotTime_ || shotTime < timeBeforeTick || swappedEarth);
    if (shotCut)
    {
        view.InvalidateTemporalHistory();
    }
    previousShotTime_ = shotTime;

    const float targetLetterbox = (mode_ == EMode::Shot && letterboxEnabled_) ? 1.0f : 0.0f;
    letterboxAlpha_ = glm::mix(letterboxAlpha_, targetLetterbox, std::min(1.0f, dt * 8.0f));

    // While roaming, the truck in play is a physics vehicle (also when the player walks away from
    // it) and every truck they parked keeps its parking spot.
    const bool roaming = (mode_ == EMode::Foot || mode_ == EMode::Drive);
    {
        SCOPED_CPU_TIMER("nw convoy");
        convoy_.Update(shotTime, ActiveTruck(), roaming, towVehicle_.TransporterIndex());
    }
    {
        SCOPED_CPU_TIMER("nw scene motion");
        // Machines keep working while the player roams; route vehicles hold back for the trucks and the suit.
        std::vector<glm::vec3> obstacles;
        if (roaming)
        {
            for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
            {
                obstacles.push_back(i == ActiveTruck() ? vehicle_.GroundPosition() : convoy_.CurrentPose(i).Position);
            }
            if (mode_ == EMode::Foot)
            {
                obstacles.push_back(suitPlayer_.Position());
            }
        }
        motion_.Update(shotTime, !roaming, dt, obstacles, GetEngine().GetPhysicsEngine());
    }
    {
        SCOPED_CPU_TIMER("nw plume");
        // A narrower jet keeps the partially powered engine legible against the sky.
        plume_.Update(shotClock_.DecorTime(), prologue_.Active && prologue_.Shot == 0 ? 0.26f : 1.0f);
    }
    refuelingNow_ = false;

    NextWandering::FCameraSample desiredCam = activeCamera_;
    nearTransporterIdx_ = -1;
    nearTransporterDist_ = 999.0f;

    if (access_.truck >= 0)
    {
        desiredCam = TickCabAccess(dt);
    }
    else if (mode_ == EMode::FreeCam)
    {
        freeCam_.Update(dt, keyForward_, keyBack_, keyLeft_, keyRight_, keyUp_, keyDown_, keyFast_);
        desiredCam = freeCam_.CurrentSample();
    }
    else if (mode_ == EMode::Foot)
    {
        TickHandAction(dt);
        NextWandering::FFootInput footIn{};
        if (!orbitalMap_.IsOpen())
        {
            footIn.Forward = keyForward_ ? 1.f : keyBack_ ? -1.f : -stick_.y;
            footIn.Right = keyRight_ ? 1.f : keyLeft_ ? -1.f : stick_.x;
            footIn.Sprint = keyFast_ || sprint_;
            footIn.Walk = keyWalk_ || walk_;
            footIn.Jump = jumpQueued_;
        }
        jumpQueued_ = false;

        NextWandering::FFootWorld footWorld{};
        footWorld.Terrains = &levelIndex_.Terrains;
        footWorld.IceBridgeBodies = &levelIndex_.IceBridgeBodyIds;
        footWorld.DeckBodies = &levelIndex_.DeckBodyIds;
        footWorld.StampBoot = [this](glm::vec2 ankle, glm::vec2 forward)
        {
            wheelTracks_.StampBoot(ankle, forward);
        };
        footWorld.RayCast = [this](const glm::vec3& origin, const glm::vec3& direction, float maxDistance)
        {
            return CameraObstacle(origin, direction, maxDistance, -1);
        };
        footWorld.BoundsMin = config_.Bounds.Min;
        footWorld.BoundsMax = config_.Bounds.Max;
        footWorld.BoundsWarningMargin = config_.Bounds.WarningMarginMeters;
        {
            SCOPED_CPU_TIMER("nw suit player");
            suitPlayer_.Update(dt, footIn, footWorld);
        }
        if (config_.Bounds.Fallen(suitPlayer_.Position()))
        {
            RecoverSuitToGarage();
        }
        nearTransporterIdx_ = NearbyAccess(false, nearTransporterDist_);
        desiredCam = suitPlayer_.BuildCameraSample();

        // The truck left behind keeps simulating, handbrake on, without burning fuel.
        if (vehicle_.IsActive())
        {
            NextWandering::FDriveInput parkedIn{};
            parkedIn.Handbrake = true;
            vehicle_.Tick(dt, GetEngine().GetPhysicsEngine(), levelIndex_.Terrains, parkedIn, true);
        }
    }
    else if (mode_ == EMode::Drive)
    {
        NextWandering::FDriveInput driveIn{};
        const bool mapOpen = haul_.Reveal != EReveal::None || winchPicker_ || northDispatch_ || orbitalMap_.IsOpen() || prologue_.Active;
        if (mapOpen)
        {
            // Looking at the map: the truck holds where it is.
            driveIn.Handbrake = true;
        }
        else
        {
            driveIn.Throttle = keyForward_ ? 1.f : throttle_;
            driveIn.Brake = keyBack_ ? 1.f : brake_;
            driveIn.Steer = keyRight_ ? 1.f : keyLeft_ ? -1.f : stick_.x;
            driveIn.Handbrake = keySpace_;
            if constexpr (NextWandering::northSample)
            {
                // Limit accumulated wheel drift on the straight departure. Steering takes over permanently.
                const glm::vec3 forward = vehicle_.BodyRotation() * glm::vec3(1, 0, 0);
                if (driveIn.Steer != 0.f || forward.x < 0.98f || vehicle_.ForwardSpeedMs() < -0.5f)
                {
                    northLaunchAssist_ = false;
                }
                if (northLaunchAssist_ && driveIn.Throttle > 0.f && !keySpace_)
                {
                    driveIn.Steer = std::clamp(-1.4f * forward.z, -0.06f, 0.06f);
                }
            }
        }

        NextPhysics* physics = GetEngine().GetPhysicsEngine();
        if (vehicle_.Drivetrain().Parked)
        {
            driveIn = {};
            driveIn.Handbrake = true;
        }
        const bool winchReel = (keyWinchReel_ || reel_) && !mapOpen;
        vehicle_.SetDamage(haul_.Book().Damage(ActiveTruck()));
        if (semis_[focus_].Body) driveIn.HitchAngle = PinAngle();
        NextWandering::FDriveInput towIn{};
        if (driveTogether_)
        {
            towIn = driveIn;
            // The nose-to-tail order determines who leads, regardless of the occupied cab.
            const bool activeInFront = winch_.HookIndex() == 1;
            follow_.Update(activeInFront ? vehicle_ : towVehicle_, activeInFront ? towVehicle_ : vehicle_,
                           activeInFront ? driveIn : towIn, activeInFront ? towIn : driveIn,
                           vehicle_.Drivetrain().Gear, winch_.LockedLength(), winch_.CableLength());
        }
        {
            SCOPED_CPU_TIMER("nw vehicle tick");
            vehicle_.Tick(dt, physics, levelIndex_.Terrains, driveIn, infiniteFuel_,
                          winchReel && winch_.IsAttached());
        }
        if (GetEngine().GetOptions().AgentValidation)
        {
            if (vehicle_.SpeedKmh() > 30.f &&
                std::none_of(vehicle_.WheelContacts().begin(), vehicle_.WheelContacts().end(), [](bool contact) { return contact; }))
                SPDLOG_INFO("[NW airborne] speed {:.1f} at {:.1f}, {:.1f}", vehicle_.SpeedKmh(),
                            vehicle_.GroundPosition().x, -vehicle_.GroundPosition().z);
            tractionLogTime_ += dt;
            if (tractionLogTime_ >= 0.5f && (vehicle_.Overturned() || winch_.HasSupport() || vehicle_.RutDepth() > 0.02f || driftSeconds_ > 0.f))
            {
                tractionLogTime_ = 0.f;
                SPDLOG_INFO("[NW traction] {} lock {} speed {:.1f} rut {:.3f} up {:.3f} assistance {} reel {}",
                            vehicle_.Drivetrain().GearCode(), vehicle_.Drivetrain().DiffLock,
                            vehicle_.SpeedKmh(), vehicle_.RutDepth(), (vehicle_.BodyRotation() * glm::vec3(0,1,0)).y,
                            winch_.HasSupport(), winchReel);
            }
            // Log fixed-distance runs and braking from the first frame of pedal input.
            auto& probe = driveProbe_;
            const int pedal = driveIn.Brake > 0 ? -1 : driveIn.Throttle > 0 ? 1 : 0;
            const auto pos = vehicle_.GroundPosition();
            if (probe.Input != pedal)
                probe = {pos, 0, vehicle_.FuelLiters(), vehicle_.SpeedKmh(), pedal};
            probe.Time += dt;
            const float distance = glm::length(glm::vec2(pos.x - probe.Start.x, pos.z - probe.Start.z));
            if ((pedal == 1 && distance >= probe.NextMark) ||
                (pedal == -1 && probe.StartSpeed > 1 && vehicle_.SpeedKmh() < 1))
            {
                SPDLOG_INFO("[NW drive] {} {} {} {} {:.2f} m {:.3f} s {:.3f} L {:.2f} to {:.2f} km/h",
                            pedal == 1 ? "pull" : "brake", vehicle_.Setup().Heavy ? "heavy" : "stock",
                            vehicle_.Setup().TireId(), NextWandering::FSurfaceQuery::SurfaceCode(vehicle_.DominantSurface()),
                            distance, probe.Time, probe.Fuel - vehicle_.FuelLiters(), probe.StartSpeed, vehicle_.SpeedKmh());
                probe.NextMark += 20;
                if (pedal == -1) probe.StartSpeed = 0;
            }
        }
        {
            SCOPED_CPU_TIMER("nw winch");
            winch_.SetExtension(haul_.Book().Expedition() ? vehicle_.Setup().CableExtension() : 0.f);
            const bool supported = winch_.HasSupport();
            if (towVehicle_.IsActive()) TickTow(dt, towIn);
            winch_.Tick(dt, physics, vehicle_, winchReel, towVehicle_.IsActive() ? &towVehicle_ : nullptr, towHook_);
            if (towVehicle_.IsActive() && !winch_.IsAttached())
            {
                ReleaseWinch();
                PushToast("牵引索已自动脱开");
            }
            if (supported && !winch_.IsAttached()) PushToast("救援索已自动脱开");
        }
        int spinning = 0;
        for (size_t i = 0; i < vehicle_.WheelSlips().size(); ++i)
        {
            if (vehicle_.WheelContacts()[i] && vehicle_.WheelSlips()[i] > 0.35f)
            {
                ++spinning;
            }
        }
        const bool stalled = driveIn.Throttle > 0.0f && !driveIn.Handbrake && !winchReel &&
                             vehicle_.SpeedKmh() < 5.0f && spinning >= 2;
        const bool deep = vehicle_.DominantSurface() == NextWandering::ESurfaceType::DeepSnow;
        if (deep && driveIn.Throttle > 0.f && !driveIn.Handbrake)
        {
            driftSeconds_ += dt;
            exitSnowSeconds_ = 0.f;
        }
        else if (!deep)
        {
            if (driftSeconds_ > 0.5f) exitSnowSeconds_ = 6.f;
            driftSeconds_ = 0.f;
            exitSnowSeconds_ = std::max(0.f, exitSnowSeconds_ - dt);
        }
        slippingSeconds_ = stalled ? std::min(9.0f, slippingSeconds_ + dt) : std::max(0.0f, slippingSeconds_ - dt * 3.0f);
        UpdateTruckBounds();

        glm::vec3 bodyVel(0.0f);
        if (physics)
        {
            if (const NextBodyID bid = vehicle_.BodyId(physics); !bid.IsInvalid())
            {
                if (const FNextPhysicsBody* body = physics->GetBody(bid))
                {
                    bodyVel = body->velocity;
                }
            }
        }
        const float fuelFrac = vehicle_.FuelLiters() / std::max(1.0f, vehicle_.FuelCapacity());
        NextWandering::FHaulTickResult haulRes;
        {
            SCOPED_CPU_TIMER("nw haul drive");
            haul_.UpdateRide(ActiveTruck(), vehicle_.BodyAcceleration(), vehicle_.ForwardSpeedMs(), vehicle_.DominantSurface(), dt);
            haulRes = haul_.TickDrive(
                dt, ActiveTruck(), vehicle_.GroundPosition(), bodyVel, vehicle_.ForwardSpeedMs(), fuelFrac);
        }
        if (haulRes.Refueling)
        {
            vehicle_.Refuel(haulRes.RefuelLiters);
            refuelingNow_ = true;
        }
        if (!haulRes.Toast.empty())
        {
            PushToast(haulRes.Toast, 2.4f);
            SyncCargoLoad(); // a destroyed fragile item leaves the bay
        }

        SCOPED_CPU_TIMER("nw vehicle camera");
        desiredCam = vehicleCamera_.Update(dt, vehicle_, cabSide_, cameraShake_);
        if (!NextWandering::northSample)
        {
            if (vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab && !semiCamera_)
            {
                if (suitPlayer_.IsActive()) suitPlayer_.Despawn();
            }
            else
            {
                const auto setup = vehicle_.Setup();
                if (const auto* seated = suitPlayer_.AccessClip(setup.Scout() ? "board_scout" : setup.Light() ? "board_light" : "board"))
                {
                    const auto seat = setup.CabSeat(cabSide_);
                    suitPlayer_.PoseDriver(*seated, vehicle_.RenderGroundPosition(), vehicle_.RenderBodyRotation(), seat);
                }
            }
        }
        SemiCamera(desiredCam);
    }
    else if (cameraRail_.HasKeys())
    {
        desiredCam = cameraRail_.Sample(shotTime);
    }

    if (roaming)
    {
        NextWandering::FOrbitalMapInput mapIn{};
        if (orbitalMap_.IsOpen())
        {
            mapIn.Forward = keyForward_ ? 1.f : keyBack_ ? -1.f : -stick_.y;
            mapIn.Right = keyRight_ ? 1.f : keyLeft_ ? -1.f : stick_.x;
            mapIn.Rotate = (keyUp_ ? 1.0f : 0.0f) - (keyDown_ ? 1.0f : 0.0f);
            mapIn.Fast = keyFast_;
        }
        SCOPED_CPU_TIMER("nw orbital map");
        orbitalMap_.Update(dt, mapIn);
        // The ground camera keeps following the player underneath, so closing lands on it.
        desiredCam = orbitalMap_.Compose(desiredCam);
        // The opening film borrows the camera; the truck idles in the yard underneath it.
        if (prologue_.Active)
        {
            if (const auto film = TickPrologue(dt)) desiredCam = *film;
        }
        else if (filmCurtain_ >= 0.0f)
        {
            filmCurtain_ += dt;
            if (filmCurtain_ > 2.0f) filmCurtain_ = -1.0f;
        }
        if (haul_.Reveal != EReveal::None) TickReveal(dt, desiredCam);
    }

    if (workLive_)
    {
        SCOPED_CPU_TIMER("nw station+save");
        UpdateStation();
        SaveWork(false);
    }
    {
        if (mode_ == EMode::Drive && !northDispatch_ && !orbitalMap_.IsOpen() && !prologue_.Active &&
            !winchPicker_ && haul_.Reveal == EReveal::None)
            UpdateRumble(dt);
        else
            StopRumble();
        SCOPED_CPU_TIMER("nw drive audio");
        UpdateDriveAudio(dt, mode_ == EMode::Drive && !northDispatch_ && !orbitalMap_.IsOpen() && !prologue_.Active);
    }
    activeCamera_ = cameraHandoff_.Update(dt, desiredCam);
    // Evaluate stage visuals, sun direction, and Earth tangent limb after activeCamera_ is updated
    // for this frame so orbital objects never lag a frame behind fast camera moves.
    const uint32_t stageMaskBefore = lastStageMask_;
    {
        SCOPED_CPU_TIMER("nw stage visuals");
        UpdateShotStageVisuals(shotTime, dt);
    }
    {
        const glm::vec3 curForward = glm::normalize(activeCamera_.Rotation * glm::vec3(0.0f, 0.0f, -1.0f));
        float angularSpeed = 0.0f;
        if (hasPrevCamForward_ && dt > 1.0e-4f)
        {
            const float cosAng = std::clamp(glm::dot(prevCamForward_, curForward), -1.0f, 1.0f);
            angularSpeed = std::acos(cosAng) / dt;
        }
        prevCamForward_ = curForward;
        hasPrevCamForward_ = true;

        const bool driveMotionBlur = (mode_ == EMode::Drive) && !orbitalMap_.IsVisible() && !cameraHandoff_.IsActive();
        if (playingShot)
        {
            const float shutterSettle = glm::smoothstep(kStationShutterSettleStart, kStationShutterSettleEnd, shotTime);
            view.SetAllowMotionBlur(true);
            view.SetMotionBlurShutterScale(IsAntarcticTake() ? NextWandering::Antarctic::ShutterScale(shotTime)
                                                             : glm::mix(1.0f, 14.0f / 20.8f, shutterSettle));
            view.SetMotionBlurMaxPixelsScale(1.0f);
        }
        else if (driveMotionBlur)
        {
            const bool inCab = !prologue_.Active && vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab;
            const float driveShutterMs = inCab ? 9.0f : 12.0f;
            const auto& settings = GetEngine().GetUserSettings();
            const float baseShutterMs = std::max(settings.MotionBlurShutterMs, 1.0f);
            const float baseMaxPx = std::max(settings.MotionBlurMaxPixels, 1.0f);
            const float angularAtten = 1.0f / (1.0f + angularSpeed * 0.45f);
            view.SetAllowMotionBlur(true);
            view.SetMotionBlurShutterScale((driveShutterMs / baseShutterMs) * angularAtten);
            view.SetMotionBlurMaxPixelsScale(36.0f / baseMaxPx);
        }
        else
        {
            view.SetAllowMotionBlur(false);
            view.SetMotionBlurShutterScale(1.0f);
            view.SetMotionBlurMaxPixelsScale(1.0f);
        }
    }
    if (roaming && haul_.Book().Semi() >= 0)
    {
        SCOPED_CPU_TIMER("nw semi");
        for (int i = 0; i < 2; ++i) TickSemi(i, dt);
        SelectSemi();
    }
    if (roaming && storyPrimed_ && !prologue_.Active && !NextWandering::northSample)
    {
        UpdateStory(dt);
    }
    TickHandCarry();
    // Run after vehicle_.Tick / UpdateTruckBounds / haul_.TickDrive so cargo props riding in
    // the truck bed follow this frame's interpolated hull transform without lagging a frame.
    {
        SCOPED_CPU_TIMER("nw haul visuals");
        haul_.UpdateVisuals(GetEngine().GetScene(), GetEngine().GetPhysicsEngine(), !roaming,
                            (lastStageMask_ & 1u) != 0u, lastStageMask_ != stageMaskBefore, dt);
    }
    if (haul_.Book().Semi() >= 0)
        for (int i = 0; i < 2; ++i)
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.Legs[i], roaming && semis_[i].LegExtension > 0.f);
    if ((lastStageMask_ & 1u) != 0u)
    {
        suitPlayer_.UpdateCrew(dt, activeCamera_.Position);
    }
    const bool truckBraking = (mode_ == EMode::Drive) && (keyBack_ || brake_ > 0.f || keySpace_ || vehicle_.Drivetrain().Parked || orbitalMap_.IsOpen());
    {
        SCOPED_CPU_TIMER("nw runtime lights");
        runtimeLights_.Update(GetEngine().GetScene(), levelIndex_, activeCamera_.Position,
                              ActiveTruck(), !roaming, truckBraking, (lastStageMask_ & 1u) != 0u,
                              shotTime, shotClock_.DecorTime(), runtimeLightsEnabled_,
                              haul_.Book().Expedition() && vehicle_.IsActive() ? vehicle_.Setup().BeamRange() : 36.f);
    }
    {
        SCOPED_CPU_TIMER("nw snowfall");
        UpdateSnowfall(shotTime, dt, warped || shotCut || (!frozen && !playingShot));
    }
    {
        SCOPED_CPU_TIMER("nw vehicle ao");
        UpdateVehicleAo();
    }
    {
        SCOPED_CPU_TIMER("nw wheel tracks");
        if (roaming)
        {
            wheelTracks_.Record(vehicle_, config_.Vehicle.WheelWidth, config_.Vehicle.WheelRadius);
        }
        wheelTracks_.UpdateVisuals(activeCamera_.Position, wheelTrackGeometry_ && (lastStageMask_ & 1u) != 0u);
    }
    GetEngine().GetScene().MarkTransformDirty();
}

bool NextWanderingGameInstance::OverrideRenderCamera(Assets::Camera& outRenderCamera) const
{
    if (menuLive_)
    {
        NextWandering::FCameraRail::FillEngineCamera(activeCamera_, outRenderCamera);
        return true;
    }
    if (!sceneReady_ || (!cameraRail_.HasKeys() && mode_ == EMode::Shot))
    {
        return false;
    }
    if (break_ == EBreak::Workshop)
    {
        NextWandering::FCameraRail::FillEngineCamera(GarageCamera(), outRenderCamera);
        return true;
    }
    NextWandering::FCameraSample renderCamera = activeCamera_;
    if (orbitRebased_)
    {
        renderCamera.Position -= stationOrigin_;
    }

    if (mode_ == EMode::Shot && cameraShake_ > 0.0f && !GetEngine().GetOptions().ReferenceMode)
    {
        const NextWandering::FCameraShakeSample shake = IsAntarcticTake()
            ? NextWandering::Antarctic::Shake(shotClock_.ShotTime(), cameraShake_)
            : NextWandering::FCameraShake::EvaluateShot(shotClock_.ShotTime(), cameraShake_);
        renderCamera.Rotation = shake.ApplyToRotation(renderCamera.Rotation);
        renderCamera.FovDeg += shake.FovDeltaDeg;
    }

    if (autoFocus_ && renderCamera.Aperture <= 1.0e-4f)
    {
        if (mode_ == EMode::Shot && IsAntarcticTake())
        {
            float plaqueDist = 30.0f;
            if (levelIndex_.PlaqueNode)
            {
                plaqueDist = std::clamp(
                    glm::length(levelIndex_.PlaqueNode->WorldTranslation() + glm::vec3(0.0f, 2.0f, 0.0f) -
                                renderCamera.Position), 4.0f, 400.0f);
            }
            NextWandering::Antarctic::Focus(shotClock_.ShotTime(), plaqueDist, renderCamera.FocalDistance,
                                            renderCamera.Aperture);
        }
        else if (mode_ == EMode::Shot)
        {
            const float t = shotClock_.ShotTime();
            float leadTruckDist = 10.0f;
            if (!levelIndex_.Transporters.empty() && levelIndex_.Transporters[0].Root)
            {
                const Assets::Node& lead = *levelIndex_.Transporters[0].Root;
                // Focus on the front cab/grille of the 14 m CN171 rather than its rear-centered origin.
                const glm::vec3 cabPos = lead.WorldTranslation() + lead.Rotation() * glm::vec3(3.6f, 2.2f, 0.0f);
                leadTruckDist = std::clamp(glm::length(cabPos - renderCamera.Position), 5.0f, 38.0f);
            }
            float nozzleDist = 260.0f;
            if (levelIndex_.NozzleNode)
            {
                nozzleDist = std::clamp(
                    glm::length(levelIndex_.NozzleNode->WorldTranslation() - renderCamera.Position),
                    80.0f, 700.0f);
            }
            float stationDist = 260.0f;
            if (levelIndex_.StationHeroNode)
            {
                stationDist = std::clamp(
                    glm::length(levelIndex_.StationHeroNode->WorldTranslation() - renderCamera.Position),
                    65.0f, 900.0f);
            }

            // Stage-driven cinema focus puller:
            //   0-4.5s  : track lead CN171 truck -> background cranes softly blurred with vertical oval bokeh
            //   10-17s  : pit / BWE arch depth focus
            //   26-29.5s: nozzle center focus
            //   30-41s  : Earth at infinity (sharp planet & plasma needles)
            //   43-54s  : Space Station ring focus -> background Earth & starfield gently separated
            const float uYard = glm::smoothstep(3.8f, 6.0f, t);
            const float uPit = glm::smoothstep(9.5f, 11.5f, t);
            const float uClimb = glm::smoothstep(17.5f, 20.0f, t);
            const float uNozzle = glm::smoothstep(25.2f, 26.8f, t);
            const float uEarth = glm::smoothstep(29.6f, 30.8f, t);
            const float uStation = glm::smoothstep(42.8f, 45.5f, t);

            float focus = glm::mix(leadTruckDist, 42.0f, uYard);
            focus = glm::mix(focus, 36.0f, uPit);
            focus = glm::mix(focus, 85.0f, uClimb);
            focus = glm::mix(focus, nozzleDist, uNozzle);
            focus = glm::mix(focus, 10000.0f, uEarth);
            focus = glm::mix(focus, stationDist, uStation);

            float aperture = glm::mix(0.14f, 0.08f, uYard);
            aperture = glm::mix(aperture, 0.14f, uPit);
            aperture = glm::mix(aperture, 0.07f, uClimb);
            aperture = glm::mix(aperture, 0.45f, uNozzle);
            aperture = glm::mix(aperture, 0.0f, uEarth);
            aperture = glm::mix(aperture, 5.5f, uStation);

            renderCamera.FocalDistance = focus;
            renderCamera.Aperture = aperture;
        }
        else if (access_.truck >= 0)
        {
            renderCamera.Aperture = 0.025f;
        }
        else if (mode_ == EMode::Drive)
        {
            vehicleCamera_.ApplyAutoFocus(renderCamera, vehicle_);
        }
        else if (mode_ == EMode::Foot)
        {
            renderCamera.FocalDistance = std::clamp(suitPlayer_.CameraArm(), 2.0f, 12.0f);
            renderCamera.Aperture = 0.035f;
        }

        if ((mode_ == EMode::Foot || mode_ == EMode::Drive) && orbitalMap_.IsVisible())
        {
            renderCamera.Aperture *= (1.0f - glm::smoothstep(0.0f, 0.45f, orbitalMap_.Progress()));
        }
    }

    if (review_.Open() || prologue_.Active)
    {
        renderCamera = activeCamera_;
    }
    NextWandering::FCameraRail::FillEngineCamera(renderCamera, outRenderCamera);
    return true;
}

void NextWanderingGameInstance::DrawDevPerfPanel()
{
    if (!devPerfPanel_.IsVisible())
    {
        return;
    }
    NextWandering::FGameMemorySummary summary{};
    summary.wheelTrackStrokes = static_cast<uint32_t>(wheelTracks_.StrokeCount());
    summary.wheelTrackRidges = static_cast<uint32_t>(wheelTracks_.RidgeCount());
    summary.voiceEntryCount = static_cast<uint32_t>(voManifest_.size());
    summary.modeName = ModeName();
    summary.takeId = config_.TakeId();

    uint64_t bytes = sizeof(*this);
    bytes += static_cast<uint64_t>(wheelTracks_.StrokeCount()) * 128u;
    bytes += static_cast<uint64_t>(wheelTracks_.RidgeCount()) * 160u;
    bytes += static_cast<uint64_t>(voManifest_.size()) * (sizeof(std::string) + sizeof(FVoiceEntry) + 64u);
    bytes += static_cast<uint64_t>(orbitLayers_.capacity()) * sizeof(std::pair<std::shared_ptr<Assets::Node>, glm::vec3>);
    bytes += static_cast<uint64_t>(garagePoses_.capacity()) * sizeof(FDisplayPose);
    bytes += static_cast<uint64_t>(garagePresets_.capacity()) * sizeof(FGaragePreset);
    bytes += static_cast<uint64_t>(truckFuel_.capacity()) * sizeof(float);
    bytes += static_cast<uint64_t>(heard_.size()) * 64u;
    summary.estimatedBytes = bytes;

    const bool wasExpanded = devPerfPanel_.IsExpanded();
    devPerfPanel_.Draw(GetEngine(), summary);
    devPanelExpanded_ = devPerfPanel_.IsExpanded();
    if (devPanelExpanded_ != wasExpanded)
    {
        UpdateDriveMouseMode();
    }
}

Runtime::FUiFrameResult NextWanderingGameInstance::RenderUiFrame(const Runtime::FUiFrameContext&)
{
    UpdateDriveMouseMode();
    // ImGui can consume mouse events before they reach the game, especially in menus.
    const auto& mouse = ImGui::GetIO();
    if ((!driveMouseLook_ && (mouse.MouseDelta.x || mouse.MouseDelta.y)) || mouse.MouseWheel ||
        ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1)) padHints_ = false;
    NextWandering::Ui::GamepadHints = padHints_;
    if (startupSplash_ && !NextWandering::FWanderingHud::SplashShowsMenu()) return {Runtime::EUiDeveloperLayer::None};
    qualityPanel_.Sample(GetEngine());
    if (break_ != EBreak::None)
    {
        UpdateRadioAudio(false);
        if (break_ == EBreak::Workshop) DrawGarage();
        else if (break_ == EBreak::Graphics)
        {
            if (qualityPanel_.Draw(GetEngine(), "返回设置")) SetBreak(EBreak::Settings);
        }
        else DrawBreak();
        DrawDevPerfPanel();
        return {Runtime::EUiDeveloperLayer::None};
    }
    const bool hideRoamCursor = sceneReady_ && !orbitalMap_.IsVisible() && !winchPicker_ && !northDispatch_ &&
                                !review_.Open() && !DevTools::FUiDevPanels::Get().IsConsoleOpen() &&
                                !devPerfPanel_.IsExpanded() &&
                                (mode_ == EMode::Foot || prologue_.Active);
    if (driveMouseLook_ || hideRoamCursor)
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    if (access_.truck >= 0)
    {
        DrawDevPerfPanel();
        return {Runtime::EUiDeveloperLayer::None};
    }
    // The HUD uses foreground draw lists, which otherwise cover the console input line.
    if (!NextWandering::northSample && DevTools::FUiDevPanels::Get().IsConsoleOpen())
    {
        ClearInputState();
        DrawDevPerfPanel();
        return {Runtime::EUiDeveloperLayer::Console};
    }
    if (!sceneReady_)
    {
        if (NextWandering::northSample)
        {
            DrawDevPerfPanel();
            return {Runtime::EUiDeveloperLayer::None};
        }
        const auto* vp = ImGui::GetMainViewport();
        auto* bg = ImGui::GetBackgroundDrawList();
        if (loadingTake_)
        {
            bg->AddRectFilled(vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y}, IM_COL32(0, 6, 16, 175));
        }
        else if (qualityPanel_.IsOpen())
        {
            if (qualityPanel_.Draw(GetEngine(), "返回主菜单")) qualityPanel_.SetOpen(GetEngine(), false);
        }
        else
        {
            const bool hasSave = store_.Status != NextWandering::FShiftStore::EStatus::Empty;
            const int resumeIndex = !store_.Blocked() && store_.Find(store_.LastTake()) ? config_.FindTake(store_.LastTake()) : -1;
            const auto menu = hud_.DrawMapSelection(config_.Takes, !GetEngine().GetSceneLoadError().empty(),
                resumeIndex, hasSave, menuConfirmNewGame_, SaveLabel());
            if (menu.Action == NextWandering::EMenuAction::Settings) qualityPanel_.SetOpen(GetEngine(), true);
            if (menu.Action == NextWandering::EMenuAction::Quit) GetEngine().RequestExit(0);
            if (menu.Action == NextWandering::EMenuAction::NewGame)
            {
                StartNewGame();
            }
            else if (menu.Action == NextWandering::EMenuAction::StartShift && menu.SelectedTake >= 0)
            {
                LoadTake(menu.SelectedTake, {}, true);
            }
            else if (menu.Action == NextWandering::EMenuAction::OpenTake && menu.SelectedTake >= 0)
            {
                LoadTake(menu.SelectedTake, {}, false);
            }
        }
        DrawDevPerfPanel();
        return {Runtime::EUiDeveloperLayer::Console};
    }

    NextWandering::FHudSnapshot snap{};
    snap.ModeName = ModeName();
    snap.SaveWarning = startShift_ && (store_.Blocked() || store_.Status == NextWandering::FShiftStore::EStatus::Failed);
    snap.ShowSave = snap.SaveWarning || (workLive_ && saveNotice_ > 0.0f);
    if (snap.ShowSave || review_.Open()) snap.SaveLabel = SaveLabel();
    snap.Reviewing = review_.Open();
    snap.Flying = review_.Playing();
    snap.FlightProgress = review_.Time / review_.duration;
    snap.ShotTime = shotClock_.ShotTime();
    snap.ShotDuration = shotClock_.Duration();
    snap.Beat = shotClock_.CurrentBeat();
    snap.BeatCount = static_cast<int>(config_.Shot.BeatTimes.size());
    snap.BeatTimes = config_.Shot.BeatTimes;
    snap.CinemaUi = CinemaUiVisible();
    if (mode_ == EMode::Shot && !IsAntarcticTake())
    {
        constexpr float stationTitleIn = 49.0f;
        snap.StationTitleAlpha = std::clamp((snap.ShotTime - stationTitleIn) / 1.8f, 0.0f, 1.0f);
    }
    snap.Paused = shotClock_.IsPaused();
    snap.Letterbox = letterboxEnabled_;
    snap.LetterboxAlpha = letterboxAlpha_;
    snap.LetterboxAspect = config_.Shot.LetterboxAspect;
    snap.ShowHud = showHud_;
    snap.LiveScad = liveWatcher_.IsLive();
    snap.LiveError = liveWatcher_.LastError();
    snap.DebugHud = debugHud_;

    snap.NearTransporter = (mode_ == EMode::Foot && nearTransporterIdx_ >= 0 && carrying_ < 0 && hand_.action == EHandAction::Idle);
    snap.NearTransporterDist = nearTransporterDist_;
    snap.NearBoundary = (mode_ == EMode::Foot && suitPlayer_.IsNearBoundary()) ||
                        (mode_ == EMode::Drive && truckNearBoundary_);
    snap.ShowControls = showControls_;
    snap.ControlsGamepadTab = controlsGamepadTab_;
    snap.CanPause = CanPause();
    FillFootPrompt(snap);
    snap.BriefOpen = briefOpen_ && !prologue_.Active;
    snap.Prologue = prologue_.Active;
    if (prologue_.Active) FillPrologueHud(snap.PrologueFilm);
    if (filmCurtain_ >= 0.0f)
    {
        // Play comes up out of the film's black while the bars draw back.
        snap.Curtain = 1.0f - glm::smoothstep(0.15f, 1.2f, filmCurtain_);
        snap.Letterbox = true;
        snap.LetterboxAlpha = std::max(snap.LetterboxAlpha, 1.0f - glm::smoothstep(0.5f, 1.9f, filmCurtain_));
    }
    if (haul_.Reveal != EReveal::None)
    {
        snap.Prologue = true;
        snap.PrologueFilm.Progress = haul_.RevealTime / (haul_.Reveal == EReveal::Bridge ? 8.f : 12.f);
        // A reveal is short and skips with one press: say so while it opens.
        snap.PrologueFilm.SkipHint = 1.0f - glm::smoothstep(2.5f, 3.2f, haul_.RevealTime);
    }
    snap.NorthDispatch = northDispatch_;
    if (NextWandering::northSample) snap.RoadX = vehicle_.GroundPosition().x;
    {
        const int truck = mode_ == EMode::Foot && nearTransporterIdx_ >= 0 ? nearTransporterIdx_
                          : ActiveTruck() >= 0                             ? ActiveTruck()
                                                                           : playerTruckIdx_;
        snap.TruckCode = TruckCode(std::max(0, truck));
    }

    if (mode_ == EMode::Drive && vehicle_.IsActive())
    {
        snap.Driving = true;
        snap.SpeedKmh = vehicle_.SpeedKmh();
        snap.Rpm = vehicle_.Rpm();
        snap.GearCode = vehicle_.Drivetrain().GearShortName();
        snap.Awd = vehicle_.Drivetrain().Awd;
        snap.DiffLock = vehicle_.Drivetrain().DiffLock;
        snap.Handbrake = keySpace_;
        snap.FuelLiters = vehicle_.FuelLiters();
        snap.FuelCapacity = vehicle_.FuelCapacity();
        snap.FuelBurnLPerMin = vehicle_.FuelBurnLPerMin();
        // The cluster names the ground only once it is something other than the packed road.
        const auto surface = vehicle_.DominantSurface();
        snap.SurfaceName = surface == NextWandering::ESurfaceType::PackedRoad ? std::string()
                                                                              : NextWandering::FSurfaceQuery::ParamsFor(surface).DisplayName;
        snap.CameraViewName = vehicleCamera_.ViewModeName();
        snap.Axles = vehicle_.Setup().Wheels() / 2;
        snap.WheelSlips = vehicle_.WheelSlips();
        snap.WheelSinks = vehicle_.WheelSinks();
        snap.WheelSurfaces = vehicle_.WheelSurfaces();

        if (vehicle_.RutDepth() > 0.12f)
            snap.SurfaceName = fmt::format("{}{}陷深 {:.0f}%", snap.SurfaceName, snap.SurfaceName.empty() ? "" : "  ",
                                           vehicle_.RutDepth() * 100.f);
        snap.WinchAttached = winch_.IsAttached();
        snap.WinchReeling = winch_.IsReeling();
        snap.WinchHookName = winch_.HookName();
        snap.WinchTargetLabel = winch_.AttachedAnchorLabel();
        if (towVehicle_.IsActive()) snap.WinchTargetLabel += driveTogether_ ? " · 联动" : " · 牵引";
        snap.WinchLength = winch_.CableLength();
        snap.WinchCandidates = winch_.InRangeCandidates();

        snap.RefuelingNow = refuelingNow_;
    }

    if (sceneReady_ && (mode_ == EMode::Foot || mode_ == EMode::Drive))
    {
        SCOPED_CPU_TIMER("nw fill haul hud");
        FillHaulHud(snap.Haul);
        if (snap.Driving)
        {
            const auto ctx = EvaluateDriveContext(&snap.DriveContextWhere, &snap.DriveContextAction,
                                                  &snap.DriveContextNote, &snap.DriveContextReady);
            if (ctx == EDriveContext::Cargo || ctx == EDriveContext::Garage)
            {
                // Handled by the dedicated site/garage card in GroundHud.
                snap.DriveContextAction.clear();
            }
        }
        if (padHints_)
        {
            NextWandering::Ui::AdaptGameplayHints(snap.Haul.RouteHint);
            NextWandering::Ui::AdaptGameplayHints(snap.Haul.HitchHint);
            NextWandering::Ui::AdaptGameplayHints(snap.Haul.Prompt);
            for (auto& truck : snap.Haul.Trucks) NextWandering::Ui::AdaptGameplayHints(truck.Equipment);
        }
        snap.Map.Overlay = orbitalMap_.OverlayAlpha();
        snap.Map.Transit = orbitalMap_.TransitAlpha();
        snap.Map.Progress = orbitalMap_.Progress();
        snap.Map.AreaMin = orbitalMap_.AreaMin();
        snap.Map.AreaMax = orbitalMap_.AreaMax();
        snap.Map.BoundsMin = config_.Bounds.Min;
        snap.Map.BoundsMax = config_.Bounds.Max;
        snap.Map.GroundY = orbitalMap_.GroundY();
        snap.Map.Focus = orbitalMap_.Focus();
        snap.Map.Yaw = orbitalMap_.Yaw();
        snap.Map.Altitude = activeCamera_.Position.y - orbitalMap_.GroundY();
        snap.Console = mapConsole_;
        Assets::Camera tmpCam{};
        NextWandering::FCameraRail::FillEngineCamera(activeCamera_, tmpCam);
        snap.HasCamera = true;
        snap.CameraView = tmpCam.ModelView;
        snap.CameraFovDeg = tmpCam.FieldOfView;
    }

    {
        SCOPED_CPU_TIMER("nw hud draw");
        if (winchPicker_ && snap.HasCamera) DrawWinchPicker(snap);
        else ApplyHudActions(hud_.Draw(snap));
    }
    const bool radioActive = !winchPicker_ && !northDispatch_ && !review_.Open() &&
                             (snap.Prologue || (!orbitalMap_.IsVisible() && showHud_));
    UpdateRadioAudio(radioActive);
    DrawDevPerfPanel();
    return {NextWandering::northSample ? Runtime::EUiDeveloperLayer::None : Runtime::EUiDeveloperLayer::Console};
}

void NextWanderingGameInstance::ApplyHudActions(const NextWandering::FHudActions& actions)
{
    if (actions.ControlsGamepadTab)
    {
        controlsGamepadTab_ = *actions.ControlsGamepadTab;
    }
    if (actions.CloseControls)
    {
        showControls_ = false;
        UpdateDriveMouseMode();
    }
    const bool console = sceneReady_ && (mode_ == EMode::Foot || mode_ == EMode::Drive) && orbitalMap_.IsOpen();
    mapHover_ = console ? actions.Hover : std::string();
    if (!console)
    {
        return;
    }
    if (actions.Review)
    {
        OpenReview();
        return;
    }
    if (actions.SelectTab)
    {
        mapConsole_.Tab = *actions.SelectTab;
    }
    if (actions.Select)
    {
        mapConsole_.Selected = *actions.Select;
    }
    if (!actions.FocusSite.empty())
    {
        if (const NextWandering::FSiteMarker* site = haul_.FindSite(actions.FocusSite))
        {
            orbitalMap_.FlyTo(site->Position);
        }
    }
    if (actions.FocusTruck >= 0 && actions.FocusTruck < static_cast<int>(convoy_.Count()))
    {
        orbitalMap_.FlyTo(actions.FocusTruck == ActiveTruck() ? vehicle_.GroundPosition()
                                                              : convoy_.CurrentPose(actions.FocusTruck).Position);
    }
    if (!actions.TrackContract.empty())
    {
        TrackContractFromMap(actions.TrackContract);
    }
    if (actions.DriveTruck >= 0)
    {
        DriveTruckFromMap(actions.DriveTruck);
    }
}

void NextWanderingGameInstance::MapPrimaryAction()
{
    const std::string& sel = mapConsole_.Selected;
    if (sel == "n017")
    {
        OpenReview();
    }
    else if (sel.rfind("contract:", 0) == 0)
    {
        TrackContractFromMap(sel.substr(9));
    }
    else if (sel.rfind("truck:", 0) == 0)
    {
        DriveTruckFromMap(std::atoi(sel.c_str() + 6));
    }
    else if (sel.rfind("site:", 0) == 0)
    {
        // 设为目标: track the contract that needs this site.
        const NextWandering::FHaulBook& book = haul_.Book();
        if (const int c = book.ContractForSite(sel.substr(5)); c >= 0)
        {
            TrackContractFromMap(book.Contracts()[static_cast<size_t>(c)].Id);
        }
    }
}

void NextWanderingGameInstance::TrackContractFromMap(const std::string& id)
{
    NextWandering::FHaulBook& book = haul_.Book();
    const int c = book.FindContract(id);
    if (c < 0 || c == book.Tracked() || book.State(c) != NextWandering::EContractState::Active)
    {
        return;
    }
    book.SetTracked(c);
    hud_.Notify(NextWandering::Ui::ENoticeKind::Info, fmt::format("追踪合同：{}", book.Contracts()[static_cast<size_t>(c)].Title));
}

void NextWanderingGameInstance::DriveTruckFromMap(int index)
{
    if (index < 0 || index >= static_cast<int>(convoy_.Count()) || index == ActiveTruck() || !IsFleetTruck(index))
    {
        return;
    }
    if (!BoardTruck(index))
    {
        return;
    }
    // The orbital descent is the hand-off: it lands on the new truck's chase camera.
    cameraHandoff_.Cancel();
    orbitalMap_.Close();
    PushToast(fmt::format("已接管 {}", TruckCode(index)));
}

bool NextWanderingGameInstance::OnKey(SDL_Event& event)
{
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) padHints_ = false;
    const bool handled = HandleKey(event);
    // Apply Tab and menu transitions before the next queued mouse event.
    UpdateDriveMouseMode();
    return handled;
}

bool NextWanderingGameInstance::HandleKey(SDL_Event& event)
{
    if (startupSplash_)
    {
        // Any key cuts the engine card short once the title scene is ready.
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) NextWandering::FWanderingHud::SkipSplash();
        return true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP)
    {
        return false;
    }
    const bool down = event.type == SDL_EVENT_KEY_DOWN;
    const bool repeat = event.key.repeat != 0;
    const SDL_Keycode key = event.key.key;
    if (down && !repeat && key == SDLK_F5 && devPerfPanel_.IsVisible())
    {
        devPerfPanel_.ToggleExpanded();
        devPanelExpanded_ = devPerfPanel_.IsExpanded();
        if (devPanelExpanded_)
        {
            ClearInputState();
        }
        return true;
    }
    if (down && !repeat && key == SDLK_ESCAPE && devPerfPanel_.IsExpanded())
    {
        devPerfPanel_.SetExpanded(false);
        devPanelExpanded_ = false;
        return true;
    }
    if (break_ != EBreak::None)
    {
        if (down && !repeat) BreakKey(key);
        return true;
    }
    if (access_.truck >= 0 || hand_.action != EHandAction::Idle) return true;
    if (haul_.Reveal != EReveal::None)
    {
        if (down && !repeat && (key == SDLK_SPACE || key == SDLK_ESCAPE || key == SDLK_RETURN))
            EndReveal();
        return true;
    }
    if (prologue_.Active)
    {
        if (down && !repeat && (key == SDLK_SPACE || key == SDLK_ESCAPE || key == SDLK_RETURN || key == SDLK_KP_ENTER))
        {
            PressSkipPrologue();
        }
        return true;
    }
    if (winchPicker_)
    {
        if ((!down && key == SDLK_TAB) || (down && key == SDLK_ESCAPE))
        {
            ClearInputState();
        }
        else if (down && !repeat && key == SDLK_G)
        {
            ReleaseWinch();
            winchPicker_ = true;
            hookPicked_ = draggingHook_ = false;
        }
        else if (down && !repeat && key == SDLK_V && CanDriveTogether())
        {
            follow_.Reset();
            driveTogether_ = !driveTogether_;
        }
        return true;
    }
    if (CanPause() && !northDispatch_ && !orbitalMap_.IsOpen())
    {
        if (key == SDLK_ESCAPE)
        {
            if (down && !repeat) SetBreak(EBreak::Menu);
            return true;
        }
        if (down && repeat && (key == SDLK_W || key == SDLK_S || key == SDLK_A || key == SDLK_D ||
                               key == SDLK_SPACE || key == SDLK_F)) return true;
    }
    if constexpr (NextWandering::northSample)
    {
        if (!sceneReady_ || key == SDLK_F8 || key == SDLK_F9 || key == SDLK_E) return true;
        if (!review_.Open() && (key == SDLK_M || key == SDLK_ESCAPE))
        {
            if (down && !repeat)
            {
                ClearInputState();
                northDispatch_ = !northDispatch_;
            }
            return true;
        }
        if (northDispatch_)
        {
            if (down && !repeat && key == SDLK_RETURN && haul_.Book().ShiftComplete())
            {
                northDispatch_ = false;
                OpenReview();
            }
            return true;
        }
    }
    if (!sceneReady_)
    {
        if (!loadingTake_ && down && !repeat && menuConfirmNewGame_)
        {
            if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
            {
                StartNewGame();
            }
            else if (key == SDLK_ESCAPE)
            {
                menuConfirmNewGame_ = false;
            }
            return true;
        }
        if (qualityPanel_.IsOpen())
        {
            if (down && !repeat)
            {
                if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) qualityPanel_.SetOpen(GetEngine(), false);
                else qualityPanel_.OnKey(key);
            }
            return true;
        }
        if (!loadingTake_ && down && (key == SDLK_UP || key == SDLK_DOWN))
        {
            hud_.MoveMenu(key == SDLK_UP ? -1 : 1);
            return true;
        }
        if (!loadingTake_ && down && !repeat && (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) && hud_.MenuBack())
        {
            return true;
        }
        if (!loadingTake_ && down && !repeat && key == SDLK_R)
        {
            if (config_.FindTake("surface") >= 0)
            {
                if (store_.Status != NextWandering::FShiftStore::EStatus::Empty)
                {
                    menuConfirmNewGame_ = true;
                }
                else
                {
                    StartNewGame();
                }
            }
            return true;
        }
        if (!loadingTake_ && down && !repeat && key == SDLK_N && !GetEngine().GetOptions().AgentValidation)
        {
            const int area = config_.FindTake("surface");
            if (area >= 0)
            {
                store_.Open(NextPlatform::UserPaths::GetUserDataDir("NextWandering") / "fleet-trial");
                LoadTake(area, {}, true);
            }
            return true;
        }
        if (!loadingTake_ && down && !repeat && (key == SDLK_PAGEDOWN || key == SDLK_PAGEUP))
        {
            const int area = config_.FindTake(key == SDLK_PAGEDOWN ? "antarctic" : "surface");
            if (area >= 0) LoadTake(area, {}, true);
            return true;
        }
        if (!loadingTake_ && down && !repeat && (key == SDLK_RETURN || key == SDLK_KP_ENTER))
        {
            hud_.ActivateMenu();
            return true;
        }
        if (!loadingTake_ && down && !repeat && key >= SDLK_1 && key <= SDLK_9)
        {
            const int index = static_cast<int>(key - SDLK_1);
            if (index < static_cast<int>(config_.Takes.size()))
            {
                LoadTake(index);
                return true;
            }
        }
        return false;
    }
    if (workLive_ && down && !repeat && key == SDLK_F6)
    {
        UpdateStation();
        Checkpoint();
        return true;
    }
    if (workLive_ && down && !repeat && key == SDLK_F7 && (event.key.mod & SDL_KMOD_CTRL) &&
        store_.Status == NextWandering::FShiftStore::EStatus::Failed)
    {
        SetBreak(EBreak::Discard);
        return true;
    }
    const bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    if (review_.Open())
    {
        if (down && !repeat && (enter || key == SDLK_ESCAPE || key == SDLK_SPACE))
        {
            if (review_.Playing())
            {
                review_.ShowReport();
                GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
            }
            else if (enter)
            {
                review_.Play();
                GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
            }
            else
            {
                CloseReview();
            }
        }
        return true;
    }
    if (showControls_)
    {
        if (down && !repeat)
        {
            if (key == SDLK_ESCAPE) showControls_ = false;
            else if (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_A || key == SDLK_D || key == SDLK_TAB)
                controlsGamepadTab_ = !controlsGamepadTab_;
            else if (key == SDLK_1) controlsGamepadTab_ = false;
            else if (key == SDLK_2) controlsGamepadTab_ = true;
        }
        return true;
    }
    if (down && !repeat && enter && !orbitalMap_.IsVisible() && !orbitalMap_.IsOpen() &&
        (mode_ == EMode::Foot || mode_ == EMode::Drive) && haul_.Book().ShiftComplete())
    {
        OpenReview();
        return true;
    }
    if (down)
    {
        cinemaInputAge_ = 0.0f;
    }

    if ((mode_ == EMode::Foot || mode_ == EMode::Drive) && orbitalMap_.IsOpen())
    {
        return OnMapKey(key, down, repeat);
    }

    // Continuous movement / driving keys
    if (mode_ == EMode::FreeCam || mode_ == EMode::Foot || mode_ == EMode::Drive)
    {
        switch (key)
        {
        case SDLK_W: keyForward_ = down; return true;
        case SDLK_S: keyBack_ = down; return true;
        case SDLK_A: keyLeft_ = down; return true;
        case SDLK_D: keyRight_ = down; return true;
        case SDLK_LSHIFT:
        case SDLK_RSHIFT: keyFast_ = down; return true;
        default: break;
        }
    }
    if (mode_ == EMode::FreeCam)
    {
        if (key == SDLK_E) { keyUp_ = down; return true; }
        if (key == SDLK_Q) { keyDown_ = down; return true; }
    }
    if (mode_ == EMode::Drive && key == SDLK_SPACE)
    {
        keySpace_ = down;
        return true;
    }
    if (mode_ == EMode::Drive && key == SDLK_F)
    {
        keyWinchReel_ = down;
        if (down && !repeat && !winch_.IsAttached())
        {
            std::string status;
            // The winch panel shows a successful hook; only say why it failed.
            if (!winch_.TryAttach(vehicle_, &status))
            {
                hud_.Notify(NextWandering::Ui::ENoticeKind::Warning, status);
            }
        }
        return true;
    }
    if (mode_ == EMode::Foot && (key == SDLK_LCTRL || key == SDLK_RCTRL))
    {
        keyWalk_ = down;
        return true;
    }
    if (mode_ == EMode::Foot && key == SDLK_SPACE && down && !repeat)
    {
        jumpQueued_ = true;
        return true;
    }

    if (!down || repeat)
    {
        return false;
    }

    // Esc: key reference while on the ground (F1-F4 belong to the engine's debug panels).
    if (key == SDLK_ESCAPE && (mode_ == EMode::Foot || mode_ == EMode::Drive))
    {
        ClearInputState();
        controlsGamepadTab_ = padHints_;
        showControls_ = true;
        return true;
    }

    // F8: Freeze-Roam <-> Lossless Return to Shot
    if (key == SDLK_F8)
    {
        if (mode_ == EMode::Shot)
        {
            EnterFootRoam();
        }
        else
        {
            ReturnToShotLossless();
        }
        return true;
    }

    // PageUp / PageDown: the other work area or cinematic take.
    if ((key == SDLK_PAGEUP || key == SDLK_PAGEDOWN) && (mode_ == EMode::Shot || workLive_) && config_.Takes.size() > 1)
    {
        const int count = static_cast<int>(config_.Takes.size());
        const int step = key == SDLK_PAGEDOWN ? 1 : count - 1;
        LoadTake((config_.ActiveTake + step) % count, {}, workLive_);
        return true;
    }

    // F9: Authoring FreeCam toggle
    if (key == SDLK_F9)
    {
        if (mode_ == EMode::Shot)
        {
            freeCam_.SyncFromSample(activeCamera_);
            mode_ = EMode::FreeCam;
            PushToast("进入自由调镜相机 (F9退出 / K记录关键帧)");
        }
        else if (mode_ == EMode::FreeCam)
        {
            mode_ = EMode::Shot;
            PushToast("返回长镜头轨道");
        }
        return true;
    }
    if (key == SDLK_K && mode_ == EMode::FreeCam)
    {
        std::string line;
        if (freeCam_.AppendKeyframeToScad(liveWatcher_.LoadPath(), config_.Shot.PathName, shotClock_.ShotTime(), line))
        {
            SPDLOG_INFO("[NextWandering] appended keyframe: {}", line);
            PushToast(fmt::format("已写入 t={:.2f}s 关键帧", shotClock_.ShotTime()));
        }
        else
        {
            PushToast("写入关键帧失败（只读场景）");
        }
        return true;
    }

    // Foot mode controls
    if (mode_ == EMode::Foot)
    {
        if (key == SDLK_E)
        {
            if (carrying_ >= 0) PushToast("先送货或到车尾放回货物");
            else TryBoardNearestTransporter();
            return true;
        }
        if (key == SDLK_T && !NextWandering::northSample)
        {
            HandAction();
            return true;
        }
        if (key == SDLK_M)
        {
            ToggleOrbitalMap();
            return true;
        }
        return false;
    }

    // Drive mode core controls (special actions live in contextual T/A or Pause/Map menus)
    if (mode_ == EMode::Drive)
    {
        if (key == SDLK_E)
        {
            BeginCabAccess(ActiveTruck(), false);
            return true;
        }
        if (key == SDLK_P)
        {
            vehicle_.TogglePark();
            PushToast(vehicle_.Drivetrain().Parked ? "已挂 P 挡 · 再按 P 解除驻车" : "已解除驻车");
            return true;
        }
        if (key == SDLK_T)
        {
            TryDriveContextInteract();
            return true;
        }
        if (key == SDLK_M)
        {
            ToggleOrbitalMap();
            return true;
        }
        if (key == SDLK_Q)
        {
            vehicle_.ToggleAwd();
            return true;
        }
        if (key == SDLK_X)
        {
            std::string reason;
            if (!vehicle_.TryToggleDiffLock(&reason))
            {
                hud_.Notify(NextWandering::Ui::ENoticeKind::Warning, reason);
            }
            return true;
        }
        if (!NextWandering::northSample && key == SDLK_C)
        {
            CycleDriveCamera();
            return true;
        }
        if (key == SDLK_TAB)
        {
            ClearInputState();
            showControls_ = false;
            winchPicker_ = true;
            hookPicked_ = draggingHook_ = false;
            if (!winch_.IsAttached()) winch_.SelectHook(vehicle_, winch_.HookIndex());
            return true;
        }
        if (key == SDLK_V && winch_.IsAttached())
        {
            if (towVehicle_.IsActive())
            {
                PushToast("先按 G 脱钩再换挂点");
                return true;
            }
            winch_.CycleHook(vehicle_);
            return true;
        }
        if (key == SDLK_G && winch_.IsAttached())
        {
            ReleaseWinch();
            return true;
        }
        if (vehicle_.Drivetrain().Parked && (key == SDLK_UP || key == SDLK_DOWN))
        {
            PushToast("请先按 P 解除驻车");
            return true;
        }
        if (key == SDLK_UP)
        {
            vehicle_.ShiftUp();
            return true;
        }
        if (key == SDLK_DOWN)
        {
            vehicle_.ShiftDown();
            return true;
        }
        return false;
    }

    // Shot mode playback controls
    if (mode_ == EMode::Shot)
    {
        if (key == SDLK_SPACE)
        {
            shotClock_.TogglePause();
            return true;
        }
        if (key == SDLK_LEFT)
        {
            shotClock_.Step(-1.0f);
            return true;
        }
        if (key == SDLK_RIGHT)
        {
            shotClock_.Step(1.0f);
            return true;
        }
        if (key >= SDLK_1 && key <= SDLK_9)
        {
            shotClock_.JumpToBeat(static_cast<int>(key - SDLK_1) + 1);
            return true;
        }
    }
    return false;
}

bool NextWanderingGameInstance::OnMapKey(SDL_Keycode key, bool down, bool repeat)
{
    switch (key)
    {
    case SDLK_W: keyForward_ = down; return true;
    case SDLK_S: keyBack_ = down; return true;
    case SDLK_A: keyLeft_ = down; return true;
    case SDLK_D: keyRight_ = down; return true;
    case SDLK_E: keyUp_ = down; return true;
    case SDLK_Q: keyDown_ = down; return true;
    case SDLK_LSHIFT:
    case SDLK_RSHIFT: keyFast_ = down; return true;
    default: break;
    }
    if (!down || repeat)
    {
        return false;
    }
    switch (key)
    {
    case SDLK_M:
    case SDLK_ESCAPE: ToggleOrbitalMap(); return true;
    case SDLK_J: CycleTrackedContract(); return true;
    case SDLK_H: showHud_ = !showHud_; return true;
    case SDLK_F8: ReturnToShotLossless(); return true;
    case SDLK_BACKSPACE: mapConsole_.Selected.clear(); return true;
    case SDLK_F: MoveMapSelection(0); return true;
    case SDLK_UP: MoveMapSelection(-1); return true;
    case SDLK_DOWN: MoveMapSelection(1); return true;
    case SDLK_LEFT:
    case SDLK_RIGHT:
        mapConsole_.Tab = static_cast<NextWandering::EMapTab>((static_cast<int>(mapConsole_.Tab) + (key == SDLK_LEFT ? 2 : 1)) % 3);
        mapConsole_.Selected.clear();
        MoveMapSelection(1);
        return true;
    case SDLK_1: mapConsole_.Tab = NextWandering::EMapTab::Contracts; return true;
    case SDLK_2: mapConsole_.Tab = NextWandering::EMapTab::Fleet; return true;
    case SDLK_3: mapConsole_.Tab = NextWandering::EMapTab::Sites; return true;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: MapPrimaryAction(); return true;
    case SDLK_N: mapConsole_.Selected = mapConsole_.Selected == "n017" ? std::string() : std::string("n017"); return true;
    // Truck and suit keys (T, E, F, B, gears...) do nothing from orbit.
    default: return false;
    }
}

bool NextWanderingGameInstance::OnMouseButton(SDL_Event& event)
{
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) padHints_ = false;
    if (devPerfPanel_.WantsPointer()) return true;
    if (startupSplash_) return true;
    if (winchPicker_ || northDispatch_) return true;
    if (access_.truck >= 0 && break_ == EBreak::None) return true;
    if (break_ != EBreak::None || review_.Open() || prologue_.Active || haul_.Reveal != EReveal::None)
    {
        return true;
    }
    if (!sceneReady_)
    {
        return false;
    }
    if (mode_ == EMode::Shot)
    {
        cinemaInputAge_ = 0.0f;
        return false;
    }
    if (event.button.button == SDL_BUTTON_RIGHT)
    {
        if (mode_ == EMode::Drive && !orbitalMap_.IsOpen()) return true;
        rmbDown_ = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        hasLastMouse_ = false;
        return true;
    }
    if (event.button.button == SDL_BUTTON_LEFT && orbitalMap_.IsOpen())
    {
        lmbDown_ = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        // The pan starts from the press point, so the first motion event already moves the map.
        lastMouse_ = glm::dvec2(event.button.x, event.button.y);
        hasLastMouse_ = lmbDown_;
        return true;
    }
    if (event.button.button == SDL_BUTTON_LEFT)
    {
        lmbDown_ = false;
    }
    return false;
}

bool NextWanderingGameInstance::OnCursorPosition(double xpos, double ypos)
{
    if (access_.truck >= 0 && break_ == EBreak::None) return true;
    if (break_ != EBreak::None || winchPicker_ || northDispatch_ || review_.Open() || prologue_.Active || haul_.Reveal != EReveal::None)
    {
        return true;
    }
    if (!sceneReady_)
    {
        return false;
    }
    const bool mapDrag = orbitalMap_.IsOpen() && (rmbDown_ || lmbDown_);
    if (mode_ == EMode::Shot)
    {
        // Moving the mouse over the long take brings up its timeline, like a video player.
        const glm::dvec2 cur(xpos, ypos);
        if (glm::length(cur - lastShotMouse_) > 2.0)
        {
            cinemaInputAge_ = 0.0f;
        }
        lastShotMouse_ = cur;
        return false;
    }
    const bool driveLook = WantsDriveMouseLook();
    if (driveLook && (xpos != 0 || ypos != 0)) padHints_ = false;
    const bool dragLook = mode_ == EMode::FreeCam && rmbDown_;
    if (!mapDrag && !driveLook && !dragLook)
    {
        return false;
    }
    glm::dvec2 delta(xpos, ypos);
    if (!driveLook || !SDL_GetWindowRelativeMouseMode(GetEngine().GetWindow().Handle()))
    {
        const glm::dvec2 cur(xpos, ypos);
        if (!hasLastMouse_)
        {
            lastMouse_ = cur;
            hasLastMouse_ = true;
            return true;
        }
        delta = cur - lastMouse_;
        lastMouse_ = cur;
    }
    if (mapDrag)
    {
        // Left drag pans the map, right drag turns and tilts it.
        if (lmbDown_)
        {
            orbitalMap_.AddPanDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
        }
        else
        {
            orbitalMap_.AddOrbitDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
        }
    }
    else if (mode_ == EMode::FreeCam)
    {
        freeCam_.AddLookDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
    }
    else if (mode_ == EMode::Foot)
    {
        suitPlayer_.AddLookDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
    }
    else if (mode_ == EMode::Drive)
    {
        vehicleCamera_.AddOrbitDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
    }
    return true;
}

bool NextWanderingGameInstance::OnScroll(double /*xoffset*/, double yoffset)
{
    padHints_ = false;
    if (devPerfPanel_.WantsPointer()) return true;
    return HandleZoom(yoffset);
}

bool NextWanderingGameInstance::HandleZoom(double yoffset)
{
    if (access_.truck >= 0 && break_ == EBreak::None) return true;
    if (break_ == EBreak::Workshop)
    {
        garageZoom_ = std::clamp(garageZoom_ - static_cast<float>(yoffset) * 0.08f, 0.55f, 1.6f);
        return true;
    }
    if (break_ != EBreak::None || review_.Open() || prologue_.Active || haul_.Reveal != EReveal::None)
    {
        return true;
    }
    if (!sceneReady_)
    {
        return false;
    }
    if (mode_ == EMode::Shot)
    {
        cinemaInputAge_ = 0.0f;
        return false;
    }
    if (mode_ == EMode::FreeCam)
    {
        freeCam_.AdjustSpeed(static_cast<float>(yoffset));
        return true;
    }
    if ((mode_ == EMode::Foot || mode_ == EMode::Drive) && orbitalMap_.IsOpen())
    {
        orbitalMap_.AdjustZoom(static_cast<float>(yoffset));
        return true;
    }
    if (mode_ == EMode::Foot)
    {
        suitPlayer_.AdjustZoom(static_cast<float>(yoffset));
        return true;
    }
    if (mode_ == EMode::Drive)
    {
        vehicleCamera_.AdjustZoom(static_cast<float>(yoffset));
        return true;
    }
    return false;
}

const char* NextWanderingGameInstance::ModeName() const
{
    if (!sceneReady_)
    {
        return loadingTake_ ? "loading" : "menu";
    }
    switch (mode_)
    {
    case EMode::FreeCam: return "freecam";
    case EMode::Foot:    return "foot";
    case EMode::Drive:   return "drive";
    case EMode::Shot:
    default:             return "shot";
    }
}

bool NextWanderingGameInstance::CinemaUiVisible() const
{
    return sceneReady_ && mode_ == EMode::Shot && (shotClock_.IsPaused() || cinemaInputAge_ < kCinemaUiSeconds);
}

bool NextWanderingGameInstance::IsFleetTruck(int index) const
{
    const NextWandering::FTransporterNodeSet* rig = convoy_.GetTransporter(index);
    return rig && rig->Fleet && haul_.Book().Available(index);
}

std::string NextWanderingGameInstance::TruckCode(int index) const
{
    if (haul_.Book().IsSemi(index)) return index == haul_.Book().Semi() ? "S04" : "S05";
    if (haul_.Book().Expedition()) return index == 0 ? "SC-04" : index == 1 ? "LT-06" : "CN171-07";
    // Convoy hull numbers: the player's lead truck is CN171-11, the rest of the fleet follows on
    // (film-only trucks take no number).
    int hull = 11;
    for (int i = 0; i < index; ++i)
    {
        hull += IsFleetTruck(i) ? 1 : 0;
    }
    if (NextWandering::northSample) return "R8-04";
    return fmt::format("CN171-{:02d}", hull);
}

void NextWanderingGameInstance::PushToast(std::string message, float seconds)
{
    hud_.Notify(NextWandering::Ui::ENoticeKind::Info, std::move(message), {}, seconds);
}

void NextWanderingGameInstance::OnInitUI()
{
    NextGameInstanceBase::OnInitUI();
    // Contract text of every take goes into the bold fonts' glyph set; the UI's own strings are in
    // UiGlyphs.inl.
    NextWandering::FConfig glyphConfig{};
    glyphConfig.Load(kConfigPath);
    std::vector<std::string> paths{glyphConfig.Contracts};
    for (const NextWandering::FTakeConfig& take : glyphConfig.Takes)
    {
        if (std::find(paths.begin(), paths.end(), take.Contracts) == paths.end())
        {
            paths.push_back(take.Contracts);
        }
    }
    std::string contracts;
    for (const std::string& path : paths)
    {
        std::vector<uint8_t> bytes;
        if (Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(path, bytes))
        {
            contracts.append(bytes.begin(), bytes.end());
        }
    }
    const float uiScale = GetEngine().GetUiHost() ? GetEngine().GetUiHost()->GetUiScale() : 1.0f;
    NextWandering::Ui::LoadFonts(uiScale, contracts);
}
