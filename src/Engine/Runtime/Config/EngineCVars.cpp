#include "Engine/Runtime/Config/EngineCVars.hpp"
#include "Engine/Runtime/Config/CVarSystem.hpp"
#include "Engine/Runtime/Config/ShowFlags.hpp"
#include "Engine/Runtime/Config/UserSettings.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Options.hpp"
#include <functional>

namespace
{
#define GK_CVAR_INT(name, obj, field, defaultValue, flags, desc) cvars.RegisterInt(name, defaultValue, &obj.field, flags, desc)
#define GK_CVAR_INT_CB(name, obj, field, defaultValue, flags, desc, cb) cvars.RegisterInt(name, defaultValue, &obj.field, flags, desc, cb)
#define GK_CVAR_INT_RANGE(name, obj, field, defaultValue, flags, desc, minValue, maxValue) cvars.RegisterInt(name, defaultValue, &obj.field, flags, desc, nullptr, minValue, maxValue)
#define GK_CVAR_UINT(name, obj, field, defaultValue, flags, desc) cvars.RegisterUInt(name, defaultValue, &obj.field, flags, desc)
#define GK_CVAR_UINT_CB(name, obj, field, defaultValue, flags, desc, cb) cvars.RegisterUInt(name, defaultValue, &obj.field, flags, desc, cb)
#define GK_CVAR_UINT_RANGE(name, obj, field, defaultValue, flags, desc, minValue, maxValue) cvars.RegisterUInt(name, defaultValue, &obj.field, flags, desc, nullptr, minValue, maxValue)
#define GK_CVAR_FLOAT(name, obj, field, defaultValue, flags, desc) cvars.RegisterFloat(name, defaultValue, &obj.field, flags, desc)
#define GK_CVAR_FLOAT_CB(name, obj, field, defaultValue, flags, desc, cb) cvars.RegisterFloat(name, defaultValue, &obj.field, flags, desc, cb)
#define GK_CVAR_FLOAT_RANGE(name, obj, field, defaultValue, flags, desc, minValue, maxValue) cvars.RegisterFloat(name, defaultValue, &obj.field, flags, desc, nullptr, minValue, maxValue)
#define GK_CVAR_BOOL(name, obj, field, defaultValue, flags, desc) cvars.RegisterBool(name, defaultValue, &obj.field, flags, desc)
#define GK_CVAR_BOOL_CB(name, obj, field, defaultValue, flags, desc, cb) cvars.RegisterBool(name, defaultValue, &obj.field, flags, desc, cb)

    void RequestSwapChainIfPossible(NextEngine* engine)
    {
        if (!engine)
        {
            return;
        }

        if (engine->GetEngineStatus() != NextRenderer::EApplicationStatus::Starting)
        {
            engine->GetRenderer().RequestRecreateSwapChain();
        }
    }

    void ApplyRendererIfPossible(NextEngine* engine, const Runtime::Config::UserSettings& settings)
    {
        if (engine != nullptr && engine->GetEngineStatus() != NextRenderer::EApplicationStatus::Starting)
        {
            engine->RequestRendererType(static_cast<Vulkan::ERendererType>(settings.RendererType));
        }
    }

    void ApplyUpscalerIfPossible(NextEngine* engine)
    {
        if (engine != nullptr && engine->GetEngineStatus() != NextRenderer::EApplicationStatus::Starting)
        {
            engine->ApplyUpscalerConfigurationFromSettings();
        }
    }

    void ApplyReferenceModeIfPossible(NextEngine* engine)
    {
        if (engine != nullptr && engine->GetEngineStatus() != NextRenderer::EApplicationStatus::Starting)
        {
            engine->ApplyReferenceModeFromOptions();
        }
    }

    void ApplyBorderlessFullscreenIfPossible(NextEngine* engine, const Runtime::Config::UserSettings& settings)
    {
        if (!engine)
        {
            return;
        }

        engine->SetBorderlessFullscreen(settings.BorderlessFullscreen);
    }
}

namespace NextCVar
{
    void RegisterEngineCVars(FCVarSystem& cvars, Runtime::Config::UserSettings& settings, Runtime::Config::ShowFlags& showFlags, NextEngine* engine)
    {
        Runtime::Config::Options& options = engine->GetOptions();
        GK_CVAR_UINT("r.temporalFrames", settings, TemporalFrames, 16, ECVarFlags::Archive,
                     "History age (frames) below which a disoccluded pixel gets extra samples; 0 disables");
        GK_CVAR_UINT("r.lowHistorySampleScale", settings, LowHistorySampleScale, 4, ECVarFlags::Archive,
                     "Sample multiplier for pixels younger than r.temporalFrames (1-16)");
        GK_CVAR_INT("r.samples", settings, NumberOfSamples, 2, ECVarFlags::Archive, "Samples per pixel");
        GK_CVAR_FLOAT_RANGE("r.camera.farPlane", settings, CameraFarPlane, Assets::defaultCameraFarPlane, ECVarFlags::Archive,
                            "Global camera far clip plane in meters", 1.0, 100000000.0);
        GK_CVAR_UINT("r.bounces", settings, NumberOfBounces, 8, ECVarFlags::Archive, "Ray bounce count");
        GK_CVAR_BOOL("r.progressiveRender", settings, ProgressiveRender, false, ECVarFlags::Archive, "Enable progressive rendering while the camera is idle");
        GK_CVAR_INT_CB("r.rendererType", settings, RendererType, 0, ECVarFlags::Archive, "Renderer type (0=PathTracing,1=SoftwareTracing,2=SoftwareModern,3=VoxelTracing,4=SoftwareModernNoAmbient,5=PathTracingLite)", std::bind(ApplyRendererIfPossible, engine, std::cref(settings)));
        GK_CVAR_BOOL_CB("r.reference", options, ReferenceMode, options.ReferenceMode, ECVarFlags::None, "Render the four-way reference renderer comparison", std::bind(ApplyReferenceModeIfPossible, engine));
        GK_CVAR_UINT("r.maxBounces", settings, MaxNumberOfBounces, 10, ECVarFlags::Archive, "Maximum ray bounce count");
        GK_CVAR_BOOL("r.gtao.enable", settings, GTAOEnable, true, ECVarFlags::Archive, "Enable half-resolution GTAO on the indirect diffuse of SoftwareModern / SoftwareModernNoAmbient");
        GK_CVAR_INT("r.gtao.quality", settings, GTAOQuality, 1, ECVarFlags::Archive, "GTAO sampling quality (0=low 16 taps,1=medium 36 taps,2=high 64 taps,3=ultra 120 taps)");
        GK_CVAR_FLOAT_RANGE("r.lod.baseThreshold", settings, LodBaseThreshold, 64.0f, ECVarFlags::Archive,
                            "Projected pixel extent at or above which a mesh draws at LOD0; each further level halves it (0 = always LOD0)",
                            0.0, 4096.0);
        GK_CVAR_FLOAT_RANGE("r.lod.shadowThresholdScale", settings, LodShadowThresholdScale, 1.0f,
                            ECVarFlags::Archive,
                            "Multiplier on r.lod.baseThreshold for sun shadow cascades (1 = same as the main view)",
                            0.0, 64.0);
        GK_CVAR_FLOAT_RANGE("r.shadow.distance", settings, SunShadowDistance, Assets::defaultSunShadowDistance,
                            ECVarFlags::Archive,
                            "View distance in meters covered by the four sun shadow cascades",
                            1.0, 100000.0);
        GK_CVAR_FLOAT_RANGE("r.shadow.splitLambda", settings, SunShadowSplitLambda, Assets::defaultSunShadowSplitLambda,
                            ECVarFlags::Archive,
                            "Sun cascade split spacing: 1 = logarithmic (sharpest near camera), 0 = uniform",
                            0.0, 1.0);
        GK_CVAR_BOOL("r.shadow.lowQuality", settings, SunShadowLowQuality, false, ECVarFlags::Archive, "Refresh one cached sun shadow cascade per frame");
        GK_CVAR_BOOL("r.lod.rayTracing", settings, RayTracingLod, true, ECVarFlags::Archive,
                     "Hardware ray tracing uses the LOD the main view picked per instance (0 = always trace LOD0)");
        GK_CVAR_UINT_RANGE("r.lod.rayTracingBias", settings, RayTracingLodBias, 0, ECVarFlags::Archive,
                           "Extra LOD levels the ray-traced proxy drops below the raster choice (0 = trace what is drawn)",
                           0, Assets::MAX_MODEL_LOD_COUNT - 1);
        GK_CVAR_FLOAT("r.gtao.radius", settings, GTAORadius, 1.0f, ECVarFlags::Archive, "GTAO world-space sampling radius");
        GK_CVAR_FLOAT("r.gtao.strength", settings, GTAOStrength, 1.0f, ECVarFlags::Archive, "Master sky-occlusion strength: scales GTAO sky darkening (1=natural, lower=lighter)");
        GK_CVAR_FLOAT("r.gtao.thickness", settings, GTAOThickness, 0.5f, ECVarFlags::Archive, "GTAO depth-discontinuity thickness heuristic in world units");
        GK_CVAR_INT("r.gtao.debugMode", settings, GTAODebugMode, 0, ECVarFlags::Archive, "GTAO debug mode (0=off,1=occlusion,2=unoccluded sky lighting)");
        GK_CVAR_BOOL("r.lightObject.screenSpaceShadow", settings, LightObjectScreenSpaceShadow, false, ECVarFlags::Archive, "Enable coarse screen-space shadows for LightObjects in SoftwareModern / SoftwareModernNoAmbient; with voxel shadows on it only adds contact detail");
        GK_CVAR_BOOL("r.lightObject.voxelShadow", settings, LightObjectVoxelShadow, true, ECVarFlags::Archive, "SoftwareModern: trace the strongest LightObjects' shadows through the ambient-cube voxels, so occluders off screen or behind other surfaces still block them");
        GK_CVAR_BOOL("r.ssr.enable", settings, ScreenSpaceReflections, true, ECVarFlags::Archive, "SoftwareModern / SoftwareModernNoAmbient: replace the probe or sky reflection with what a reflected ray finds on screen");
        GK_CVAR_UINT_RANGE("r.ssr.steps", settings, ScreenSpaceReflectionSteps, 32, ECVarFlags::Archive, "Maximum screen-space reflection march steps (fewer on short rays)", 4, 128);
        GK_CVAR_FLOAT_RANGE("r.ssr.maxRoughness", settings, ScreenSpaceReflectionMaxRoughness, 0.6f, ECVarFlags::Archive, "Perceptual roughness at which screen-space reflections give way to the probes entirely", 0.0, 1.0);
        GK_CVAR_FLOAT_RANGE("r.lightObject.screenSpaceShadowDistance", settings, LightObjectShadowDistance, 6.0f, ECVarFlags::Archive, "World-space distance the screen-space LightObject shadow marches; shorter is cheaper and leaks more", 0.0, 64.0);
        GK_CVAR_UINT_RANGE("r.lightObject.maxShadowedLights", settings, LightObjectMaxShadowedLights, 2, ECVarFlags::Archive, "Maximum strongest LightObjects that cast shadows per pixel", 0, 2);
        GK_CVAR_UINT_RANGE("r.lightObject.screenSpaceShadowSteps", settings, LightObjectShadowSteps, 12, ECVarFlags::Archive, "Maximum adaptive screen-space LightObject shadow steps (4-12)", 4, 12);
        GK_CVAR_INT_RANGE("r.lightGrid.cascades", settings, LightGridCascadeCount, 3, ECVarFlags::Archive, "Cascaded world-space light grid cascade count (0 = disabled, fall back to the global light CDF)", 0, 3);
        GK_CVAR_FLOAT_RANGE("r.lightGrid.cellSize", settings, LightGridBaseCellSize, 2.0f, ECVarFlags::Archive, "Cascade 0 cell size in world units; each further cascade is 4x coarser", 0.25, 32.0);
        GK_CVAR_FLOAT("r.lightGrid.cullThreshold", settings, LightGridCullThreshold, 1.0e-4f, ECVarFlags::Archive, "Minimum contribution a light must reach in a cell to be stored there");
        GK_CVAR_BOOL("r.atmosphere.enable", settings, AtmosphereEnable, true, ECVarFlags::Archive, "Master switch for the procedural atmosphere; off falls every consumer back to the IBL sky");
        GK_CVAR_FLOAT_RANGE("r.atmosphere.skyViewLutScale", settings, AtmosphereSkyViewLutScale, 1.0f, ECVarFlags::Archive, "Sky-view LUT resolution scale", 0.25, 2.0);
        GK_CVAR_INT_RANGE("r.atmosphere.debugMode", settings, AtmosphereDebugMode, 0, ECVarFlags::None, "Atmosphere debug mode (0=off,1=in-scatter,2=transmittance,3=sky LUT)", 0, 3);
        GK_CVAR_BOOL("r.atmosphere.volumetricShadow", settings, AtmosphereVolumetricShadow, false, ECVarFlags::Archive, "Enable 4-cascade sun CSM shadowed volumetric height fog (God Rays) and Mie forward scattering");
        GK_CVAR_BOOL("r.atmosphere.lowQuality", settings, AtmosphereLowQuality, false, ECVarFlags::Archive, "Reduce atmosphere LUT and volumetric fog raymarch steps");
        GK_CVAR_UINT_CB("r.upscaler.qualityMode", settings, SuperResolution, 5, ECVarFlags::Archive, "Upscaler quality mode (0=Quality,1=Balanced,2=Performance,3=Ultra Performance,4=Native/DLAA,5=Auto)", std::bind(ApplyUpscalerIfPossible, engine));
        GK_CVAR_INT_CB("r.upscaler.type", settings, UpscalerType, 4, ECVarFlags::Archive, "Upscaler type (0=None,1=DLSS,2=DLSS Ray Reconstruction,3=FidelityFX FSR,4=Native TAAU,5=SGSR2)", std::bind(ApplyUpscalerIfPossible, engine));
        GK_CVAR_FLOAT_RANGE("r.taau.historyWeight", settings, NativeTAAUHistoryWeight, 0.97f, ECVarFlags::Archive, "Native TAAU stable-history blend weight", 0.5, 0.98);
        GK_CVAR_FLOAT_RANGE("r.taau.sharpness", settings, NativeTAAUSharpness, 0.25f, ECVarFlags::Archive, "Native TAAU display-resolution adaptive sharpening", 0.0, 1.0);
        GK_CVAR_BOOL("r.taau.lowQuality", settings, NativeTAAULowQuality, false, ECVarFlags::Archive, "Use inexpensive bilinear current and history reconstruction for native TAAU");
        GK_CVAR_FLOAT_RANGE("r.fsr.shadingChangeScale", settings, FsrShadingChangeScale, 0.40f, ECVarFlags::Archive, "FidelityFX FSR 3.1 shading-change sensitivity (SDK default 1.0; lower keeps Monte Carlo noise from shrinking the history clip box)", 0.0, 2.0);
        GK_CVAR_FLOAT_RANGE("r.fsr.velocityFactor", settings, FsrVelocityFactor, 0.35f, ECVarFlags::Archive, "FidelityFX FSR 3.1 velocity factor (SDK default 1.0; lower keeps more history under slow camera motion)", 0.0, 1.0);
        GK_CVAR_BOOL("r.upscaler.postFilter", settings, TemporalUpscalerPostFilter, false, ECVarFlags::Archive, "Apply display-resolution bilateral noise and firefly suppression after supported temporal upscalers");
        GK_CVAR_UINT_RANGE("r.upscaler.postFilterPasses", settings, TemporalUpscalerPostFilterPasses, 3, ECVarFlags::Archive, "Temporal upscaler post-filter a-trous pass count", 1, 4);
        GK_CVAR_FLOAT_RANGE("r.upscaler.postFilterStrength", settings, TemporalUpscalerPostFilterStrength, 0.65f, ECVarFlags::Archive, "Temporal upscaler post-filter blend strength", 0.0, 1.0);
        GK_CVAR_FLOAT_RANGE("r.upscaler.postFilterLumaSigma", settings, TemporalUpscalerPostFilterLumaSigma, 0.10f, ECVarFlags::Archive, "Temporal upscaler post-filter compressed-domain color/luminance edge threshold", 0.01, 0.5);
        GK_CVAR_FLOAT_RANGE("r.upscaler.fireflySigma", settings, TemporalUpscalerFireflySigma, 2.5f, ECVarFlags::Archive, "Temporal upscaler and compose isolated highlight rejection threshold in neighborhood standard deviations", 0.1, 8.0);
        GK_CVAR_BOOL("r.disocclusionFilter", settings, DisocclusionFilter, true, ECVarFlags::Archive,
                     "Spatially filter diffuse lighting where the temporal upscaler has no history yet (not under Ray Reconstruction)");
        GK_CVAR_UINT("r.disocclusionFilter.frames", settings, DisocclusionFilterFrames, 20, ECVarFlags::Archive,
                     "History age (frames) at which the disocclusion filter has faded out completely");
        GK_CVAR_UINT("r.disocclusionFilter.passes", settings, DisocclusionFilterPasses, 5, ECVarFlags::Archive,
                     "A-trous passes for a just-disoccluded pixel (2-5; radius doubles per pass)");
        GK_CVAR_BOOL("r.disocclusionFilter.specular", settings, DisocclusionFilterSpecular, true, ECVarFlags::Archive,
                     "Also filter glossy specular (roughness > 0.15, at most 3 passes) where the upscaler has no history yet");
        GK_CVAR_BOOL("r.sampling.sobol", settings, SobolSampling, true, ECVarFlags::Archive, "Draw the path tracer's first bounce and its light sample from a per-pixel Owen-scrambled Sobol sequence instead of white noise");
        GK_CVAR_BOOL("r.compose.fireflyClamp", settings, ComposeFireflyClamp, true, ECVarFlags::Archive, "Reject isolated render-resolution fireflies before temporal upscaling (disabled for progressive reference rendering)");
        GK_CVAR_BOOL_CB("r.frameGeneration", settings, FrameGeneration, false, ECVarFlags::Archive, "Enable frame generation for the selected upscaler type", std::bind(RequestSwapChainIfPossible, engine));
        GK_CVAR_UINT_CB("r.frameGeneration.multiplier", settings, FrameGenerationMultiplier, 2, ECVarFlags::Archive, "Frame generation multiplier (2-4 when supported)", std::bind(RequestSwapChainIfPossible, engine));
        GK_CVAR_UINT("r.frameGeneration.frameLimitFps", settings, FrameGenerationFrameLimitFps, 0, ECVarFlags::Archive, "Base frame-rate limit while frame generation is enabled (0=unlimited)");
        GK_CVAR_BOOL("r.framePacing", settings, FramePacing, true, ECVarFlags::Archive, "Advance the simulation by the display period per presented frame instead of by the wall-clock loop period (vsync present modes only)");
        GK_CVAR_BOOL("r.framePacing.limitBurst", settings, FramePacingLimitBurst, true, ECVarFlags::Archive, "Stop the frame loop from draining a burst of acquired swapchain images faster than the display can show them");
        GK_CVAR_UINT("r.upscaler.jitterFrames", settings, UpscalerJitterFrames, 16, ECVarFlags::Archive, "Fallback temporal upscaler projection jitter sequence length (clamped to 1-256)");
        GK_CVAR_BOOL("r.upscaler.jitterInvertY", settings, UpscalerJitterInvertY, false, ECVarFlags::Archive, "Invert temporal upscaler projection jitter Y for diagnostics");
        GK_CVAR_BOOL("r.checkerboardRendering", settings, CheckerboardRendering, false, ECVarFlags::Archive, "Shade one checkerboard pixel parity per frame and reconstruct the missing parity before temporal upscaling");
        GK_CVAR_BOOL("r.tracing.exitAfterFirst", settings, ExitAfterFirst, false, ECVarFlags::Archive, "Terminate tracing after the first non-dielectric surface hit");
        GK_CVAR_FLOAT("r.heatmapScale", settings, HeatmapScale, 1.0f, ECVarFlags::Archive, "Profiler heatmap scale");
        GK_CVAR_BOOL_CB("r.hdrOutput", settings, HdrOutput, true, ECVarFlags::Archive, "Use HDR when available unless --forcesdr is set", std::bind(RequestSwapChainIfPossible, engine));
        GK_CVAR_FLOAT_RANGE("r.hdr.paperWhiteNit", settings, HdrPaperWhiteNit, 0.f, ECVarFlags::Archive, "HDR-only paper white in nits (0 inherits r.paperWhiteNit)", 0.0, 1600.0);
        GK_CVAR_FLOAT("r.paperWhiteNit", settings, PaperWhiteNit, 600.0f, ECVarFlags::Archive, "Paper white nit");
        GK_CVAR_BOOL("r.exposure.auto", settings, AutoExposure, false, ECVarFlags::Archive, "Adapt display exposure to scene luminance");
        GK_CVAR_FLOAT_RANGE("r.exposure.target", settings, AutoExposureTargetLuminance, 0.18f, ECVarFlags::Archive, "Auto exposure middle-gray luminance", 0.01, 0.8);
        GK_CVAR_FLOAT_RANGE("r.exposure.minEV", settings, AutoExposureMinEV, -2.0f, ECVarFlags::Archive, "Minimum auto exposure adjustment in stops", -8.0, 8.0);
        GK_CVAR_FLOAT_RANGE("r.exposure.maxEV", settings, AutoExposureMaxEV, 4.0f, ECVarFlags::Archive, "Maximum auto exposure adjustment in stops", -8.0, 8.0);
        GK_CVAR_FLOAT_RANGE("r.exposure.speedToDark", settings, AutoExposureSpeedToDark, 1.0f, ECVarFlags::Archive, "Adaptation rate when entering darkness (1/s)", 0.05, 20.0);
        GK_CVAR_FLOAT_RANGE("r.exposure.speedToLight", settings, AutoExposureSpeedToLight, 3.0f, ECVarFlags::Archive, "Adaptation rate when entering light (1/s)", 0.05, 20.0);
        GK_CVAR_FLOAT_RANGE("r.exposure.compensationEV", settings, AutoExposureCompensationEV, 0.0f, ECVarFlags::Archive, "Auto exposure brightness bias in stops", -4.0, 4.0);
        GK_CVAR_BOOL("r.bloom", settings, BloomEnable, false, ECVarFlags::Archive, "Enable linear HDR dual-filter bloom before tone mapping");
        GK_CVAR_BOOL("r.bloom.lowQuality", settings, BloomLowQuality, false, ECVarFlags::Archive, "Use quarter-resolution bloom without anamorphic streaks");
        GK_CVAR_FLOAT_RANGE("r.bloom.intensity", settings, BloomIntensity, 0.18f, ECVarFlags::Archive, "Linear HDR bloom blend intensity", 0.0, 2.0);
        GK_CVAR_FLOAT_RANGE("r.bloom.threshold", settings, BloomThreshold, 1.15f, ECVarFlags::Archive, "Bloom luminance threshold relative to display white", 0.0, 50.0);
        GK_CVAR_FLOAT_RANGE("r.bloom.anamorphicIntensity", settings, BloomAnamorphicIntensity, 0.0f, ECVarFlags::Archive, "Anamorphic horizontal lens streak intensity (0=off)", 0.0, 2.0);
        GK_CVAR_INT_RANGE("r.tonemap.operator", settings, TonemapOperator, 0, ECVarFlags::Archive, "Tone mapping operator (0=GT, 1=AgX, 2=ACES)", 0, 2);
        GK_CVAR_FLOAT_RANGE("r.post.vignette", settings, PostVignette, 0.0f, ECVarFlags::Archive, "Linear HDR optical vignette strength (0=off)", 0.0, 2.0);
        GK_CVAR_FLOAT_RANGE("r.post.halation", settings, PostHalation, 0.0f, ECVarFlags::Archive, "Red-sensitive film halation strength around high-contrast highlights (0=off)", 0.0, 1.0);
        GK_CVAR_FLOAT_RANGE("r.post.chromaticAberration", settings, PostChromaticAberration, 0.0f, ECVarFlags::Archive, "Outer-ring radial chromatic aberration pixel scale (0=off)", 0.0, 4.0);
        GK_CVAR_FLOAT_RANGE("r.post.filmGrain", settings, PostFilmGrain, 0.0f, ECVarFlags::Archive, "Luminance-envelope temporal film grain intensity (0=off)", 0.0, 0.25);
        GK_CVAR_FLOAT_RANGE("r.post.sharpen", settings, PostSharpen, 0.0f, ECVarFlags::Archive, "Anti-ringing adaptive sharpening (RCAS) strength before bloom and grain (0=off)", 0.0, 1.0);
        GK_CVAR_FLOAT_RANGE("r.post.lensDirt", settings, PostLensDirt, 0.0f, ECVarFlags::Archive, "Procedural optical lens dirt and frost bloom diffraction mask intensity (0=off)", 0.0, 2.0);
        GK_CVAR_BOOL("r.post.dither", settings, PostDither, false, ECVarFlags::Archive, "Enable triangular blue-noise dithering for 8-bit SDR output to eliminate banding");
        GK_CVAR_BOOL("r.dof.enable", settings, DepthOfFieldEnable, false, ECVarFlags::Archive, "Enable post-upscale anamorphic oval bokeh depth of field");
        GK_CVAR_BOOL("r.dof.lowQuality", settings, DepthOfFieldLowQuality, false, ECVarFlags::Archive, "Gather depth of field at half resolution with depth-guided compositing");
        GK_CVAR_FLOAT_RANGE("r.dof.anamorphicSqueeze", settings, DepthOfFieldAnamorphicSqueeze, 1.0f, ECVarFlags::Archive, "Anamorphic bokeh vertical squeeze ratio (1.0=circular, 1.8=anamorphic oval)", 0.5, 3.0);
        GK_CVAR_FLOAT_RANGE("r.dof.maxCoC", settings, DepthOfFieldMaxCoC, 14.0f, ECVarFlags::Archive, "Maximum depth of field blur radius in output pixels at 1080p", 2.0, 32.0);
        GK_CVAR_BOOL("r.motionBlur", settings, MotionBlurEnable, false, ECVarFlags::Archive, "Enable post-upscale camera and object motion blur in the main view");
        GK_CVAR_FLOAT_RANGE("r.motionBlur.shutterMs", settings, MotionBlurShutterMs, 8.3f, ECVarFlags::Archive, "Motion blur shutter duration in milliseconds", 0.0, 50.0);
        GK_CVAR_FLOAT_RANGE("r.motionBlur.maxPixels", settings, MotionBlurMaxPixels, 24.0f, ECVarFlags::Archive, "Maximum motion blur span in output pixels at 1080p", 0.0, 128.0);
        GK_CVAR_BOOL("ui.showOverlay", settings, ShowOverlay, true, ECVarFlags::Archive, "Show overlay");
        GK_CVAR_BOOL("sys.tickPhysics", settings, TickPhysics, true, ECVarFlags::Archive, "Tick physics system");
        GK_CVAR_BOOL("sys.tickAnimation", settings, TickAnimation, true, ECVarFlags::Archive, "Tick animation system");
        GK_CVAR_BOOL_CB("sys.borderlessFullscreen", settings, BorderlessFullscreen, settings.BorderlessFullscreen, ECVarFlags::Archive, "Toggle borderless fullscreen mode", std::bind(ApplyBorderlessFullscreenIfPossible, engine, std::cref(settings)));
        GK_CVAR_FLOAT("sys.ldrawLduToWorldScale", settings, LDrawLduToWorldScale, 0.02f, ECVarFlags::Archive, "World-space units represented by one LDraw LDU when loading .ldr/.mpd scenes");
        GK_CVAR_FLOAT("sys.scadToWorldScale", settings, ScadToWorldScale, 1.0f, ECVarFlags::Archive, "Uniform world scale applied when loading .scad scenes (1 unit -> N meters)");
        GK_CVAR_FLOAT("sys.sceneEpsilonScale", settings, SceneEpsilonScale, 1.0f, ECVarFlags::Archive, "Scene epsilon scale");
        // The grid geometry below is applied by the next level load. Runtime changes do not restart
        // voxelization, distance-field generation, or ambient-cube baking for the current scene.
        GK_CVAR_FLOAT_RANGE("sys.ambientCubeUnit", settings, AmbientCubeUnit, 0.25f, ECVarFlags::Archive, "Cascade 0 ambient cube / voxel size in world units; smaller resolves finer detail over a proportionally smaller volume", 0.02, 2.0);
        GK_CVAR_FLOAT("sys.ambientCubeOffsetX", settings, AmbientCubeOffsetX, 0.0f, ECVarFlags::Archive, "Ambient cube offset X in world units");
        GK_CVAR_FLOAT("sys.ambientCubeOffsetY", settings, AmbientCubeOffsetY, 0.0f, ECVarFlags::Archive, "Ambient cube offset Y in world units");
        GK_CVAR_FLOAT("sys.ambientCubeOffsetZ", settings, AmbientCubeOffsetZ, 0.0f, ECVarFlags::Archive, "Ambient cube offset Z in world units");
        GK_CVAR_INT_RANGE("sys.ambientCubeCascadeCount", settings, AmbientCubeCascadeCount, 3, ECVarFlags::Archive, "Ambient cube cascade count; raising it above the count the scene was allocated for only takes effect after a scene reload", 1, Assets::CUBE_CASCADE_MAX);
        GK_CVAR_FLOAT_RANGE("sys.ambientCubeCascadeRatio", settings, AmbientCubeCascadeRatio, 2.0f, ECVarFlags::Archive, "Ambient cube unit multiplier between consecutive cascades", 1.0, 8.0);
        GK_CVAR_UINT_RANGE("sys.ambientCubeBrickCacheMB", settings, AmbientCubeBrickCacheMB, Runtime::Config::UserSettings{}.AmbientCubeBrickCacheMB, ECVarFlags::Archive, "System memory for ambient cube bricks a window scrolled away from: a window that comes back restores them instead of rebaking (20 KB a brick, least recently used dropped first; 0 disables)", 0, 4096);
        GK_CVAR_BOOL("sys.ambientCubeDynamicUpdate", settings, AmbientCubeDynamicUpdate, true, ECVarFlags::Archive, "Re-voxelize the ambient cube bricks where scene geometry was added, removed or moved, and rebake the probes around them; off keeps the voxels from the last full bake");
        GK_CVAR_BOOL("sys.ambientCubeFollow", settings, AmbientCubeFollow, false, ECVarFlags::Archive, "Fit the voxel / ambient cube cascades to the scene: the ratio adapts so the coarsest cascade covers the whole map, and sys.ambientCubeCascadeRatio is ignored. Applied by the next level load");
        GK_CVAR_FLOAT("sys.ambientCubePoolBrickRatio", settings, AmbientCubePoolBrickRatio, 0.5f, ECVarFlags::Archive, "Ambient cube sparse pool capacity as a ratio of full bricks per cascade");
        GK_CVAR_UINT_RANGE("r.ambientCube.bakeTargetFps", settings, AmbientCubeBakeTargetFps, 60, ECVarFlags::Archive, "Target total frame rate while ambient cube baking is active", 1, 240);
        GK_CVAR_UINT_RANGE("r.ambientCube.publishPasses", settings, AmbientCubePublishPasses, 4, ECVarFlags::Archive, "Bake passes a probe needs before interpolation uses it; unpublished probes are skipped and the gather falls through to a coarser cascade (0 uses every allocated probe)", 0, 32);
        GK_CVAR_UINT_RANGE("r.ambientCube.blendCells", settings, AmbientCubeBlendCells, 8, ECVarFlags::Archive, "Cascade transition band in cells: over this width before each window face inside the scene, the next coarser cascade takes over, its share rising to 1 at the face. SoftwareModern gathers both and mixes them; the bake and the tracing renderers pick one at random and average (Y uses half; 0 switches cascades abruptly)", 0, 32);
        GK_CVAR_INT_RANGE("r.ambientCube.debugView", settings, AmbientCubeDebugView, 0, ECVarFlags::None, "Ambient cube debug view (0=off, 1=finest cascade, 2=state: magenta outside every cascade, red no cube brick, yellow unpublished, blue published)", 0, 2);
        GK_CVAR_BOOL("r.ambientCube.diskCache", settings, AmbientCubeDiskCache, true, ECVarFlags::Archive, "Reuse the ambient bake from disk when the scene structure is unchanged; disable while iterating on the bake shaders");
        GK_CVAR_FLOAT_RANGE("r.gi.indirectIntensity", settings, IndirectIntensity, 1.0f, ECVarFlags::Archive, "Multiplier on the indirect term only (SHARC cache hit + ambient cube path terminal); direct sun/sky are untouched, so raising it strengthens bounce light without raising contrast", 0.0, 8.0);
        GK_CVAR_FLOAT_RANGE("r.gi.multiBounceIntensity", settings, MultiBounceIntensity, 1.0f, ECVarFlags::Archive, "Weight per bounce order past the first in the SHARC cache (order n scales by this^(n-1)); 0 leaves only once-bounced direct light, 1 is physical. PathTracing only", 0.0, 4.0);
        GK_CVAR_BOOL("sys.hdrTextureStreaming", settings, StreamHDRTextures, true, ECVarFlags::Archive, "Keep inactive HDR environment textures at their lowest mip and promote the active sky on demand");
        GK_CVAR_UINT("r.sharc.entriesPow2", settings, SharcEntriesPow2, 21, ECVarFlags::Archive, "SHARC cache entry count as log2");
        GK_CVAR_FLOAT("r.sharc.updateSampleRatio", settings, SharcUpdateSampleRatio, 0.25f, ECVarFlags::Archive, "Fraction of pixels used by SHARC update pass");
        GK_CVAR_INT("r.sharc.debugMode", settings, SharcDebugMode, 0, ECVarFlags::Archive, "SHARC debug mode (0=off,1=cache hit,2=cache miss,3=occupancy,4=radiance mosaic,5=stale/sample/frame heatmap)");
        GK_CVAR_UINT("r.sharc.queryMinBounce", settings, SharcQueryMinBounce, 1, ECVarFlags::Archive, "Minimum bounce index for SHARC query");
        GK_CVAR_BOOL("r.pt.reference", settings, PathTracingReference, false, ECVarFlags::None, "PathTracing as an unbiased reference: no SHARC query, no ReSTIR, light sampling at every bounce, Russian roulette up to r.bounces; for comparing other renderers against");
        GK_CVAR_FLOAT("r.sharc.queryRoughnessMin", settings, SharcQueryRoughnessMin, 0.35f, ECVarFlags::Archive, "Minimum material roughness for SHARC query");
        GK_CVAR_FLOAT("r.sharc.sceneScale", settings, SharcSceneScale, 100.0f, ECVarFlags::Archive, "Official SHARC hash grid world-space scene scale; higher values produce smaller voxels");
        GK_CVAR_FLOAT("r.sharc.levelBias", settings, SharcLevelBias, 0.0f, ECVarFlags::Archive, "Official SHARC hash grid LOD bias");
        GK_CVAR_FLOAT("r.sharc.radianceScale", settings, SharcRadianceScale, 1000.0f, ECVarFlags::Archive, "Official SHARC integer accumulation radiance scale");
        GK_CVAR_UINT("r.sharc.accumulatedFrameMax", settings, SharcAccumulatedFrameMax, 64, ECVarFlags::Archive, "Official SHARC maximum temporal accumulation frames");
        GK_CVAR_UINT("r.sharc.responsiveFrameMax", settings, SharcResponsiveFrameMax, 8, ECVarFlags::Archive, "Official SHARC responsive temporal accumulation frames");
        GK_CVAR_UINT("r.sharc.staleFrameMax", settings, SharcStaleFrameMax, 180, ECVarFlags::Archive, "Official SHARC stale frame eviction threshold");
        GK_CVAR_BOOL("r.restir.enable", settings, RestirEnable, false, ECVarFlags::Archive, "Enable ReSTIR DI resampling for PathTracing primary-surface light direct lighting");
        GK_CVAR_UINT_RANGE("r.restir.candidates", settings, RestirCandidates, 8, ECVarFlags::Archive, "ReSTIR initial candidate count per pixel", 1, 64);
        GK_CVAR_BOOL("r.restir.temporal", settings, RestirTemporal, true, ECVarFlags::Archive, "Enable ReSTIR temporal reservoir reuse");
        GK_CVAR_UINT_RANGE("r.restir.mClamp", settings, RestirMClamp, 160, ECVarFlags::Archive, "ReSTIR temporal reservoir M clamp", 1, 4096);
        GK_CVAR_BOOL("r.restir.spatial", settings, RestirSpatial, true, ECVarFlags::Archive, "Enable ReSTIR spatial reservoir reuse");
        GK_CVAR_UINT_RANGE("r.restir.spatialSamples", settings, RestirSpatialSamples, 5, ECVarFlags::Archive, "ReSTIR spatial reuse neighbor count", 1, 16);
        GK_CVAR_FLOAT_RANGE("r.restir.spatialRadius", settings, RestirSpatialRadius, 16.0f, ECVarFlags::Archive, "ReSTIR spatial reuse radius in pixels", 1.0, 128.0);
        GK_CVAR_INT_RANGE("r.restir.debugMode", settings, RestirDebugMode, 0, ECVarFlags::None, "ReSTIR debug (0=off,1=M heatmap,2=W,3=winner light id,4=reuse proxy)", 0, 4);
        GK_CVAR_BOOL("show.debugLighting", showFlags, DebugDraw_Lighting, false, ECVarFlags::None, "Debug draw lighting");
        GK_CVAR_BOOL("show.debugAreaLights", showFlags, DebugDraw_AreaLights, false, ECVarFlags::None, "Debug draw scene finite and point lights");
        GK_CVAR_BOOL("show.debugBoundingBox", showFlags, DebugDraw_BoundingBox, false, ECVarFlags::None, "Debug draw bounding box");
        GK_CVAR_BOOL("debug.physics.overlay", showFlags, DebugPhysicsOverlay, false, ECVarFlags::None, "Show physics debug overlay");
        GK_CVAR_BOOL("debug.graphics.panel", showFlags, DebugGraphicsPanel, false, ECVarFlags::None, "Show graphics debug panel");
        GK_CVAR_BOOL("debug.cvar.panel", showFlags, DebugCVarPanel, false, ECVarFlags::None, "Show the developer CVar editor");
        GK_CVAR_BOOL("debug.profile.overlay", showFlags, DebugProfileOverlay, false, ECVarFlags::None, "Show runtime statistics overlay");
        GK_CVAR_BOOL("show.debugPhysicsBodies", showFlags, DebugDraw_PhysicsBodies, false, ECVarFlags::None, "Debug draw physics bodies");
        GK_CVAR_BOOL("show.visualDebug", showFlags, ShowVisualDebug, false, ECVarFlags::None, "Show visual debug");
        GK_CVAR_BOOL("show.edge", showFlags, ShowEdge, false, ECVarFlags::None, "Show selected edge highlight");
        GK_CVAR_BOOL("show.debugSkeleton", showFlags, ShowDebugSkeleton, false, ECVarFlags::None, "Show debug skeleton");
        GK_CVAR_BOOL("show.grid", showFlags, ShowGrid, true, ECVarFlags::None, "Show grid");
        GK_CVAR_BOOL("show.wireframe", showFlags, ShowWireframe, false, ECVarFlags::None, "Show wireframe");
        GK_CVAR_BOOL("show.wireframe.xray", settings, WireframeXRay, false, ECVarFlags::Archive,
                     "Draw wireframe edges through geometry instead of letting scene depth occlude them");
        GK_CVAR_UINT("show.wireframe.colorMode", settings, WireframeColorMode, 0, ECVarFlags::Archive,
                     "Wireframe colouring (0=uniform, 1=tint by LOD level)");
    }

}

namespace
{
#undef GK_CVAR_INT
#undef GK_CVAR_INT_CB
#undef GK_CVAR_INT_RANGE
#undef GK_CVAR_UINT
#undef GK_CVAR_UINT_CB
#undef GK_CVAR_UINT_RANGE
#undef GK_CVAR_FLOAT
#undef GK_CVAR_FLOAT_CB
#undef GK_CVAR_FLOAT_RANGE
#undef GK_CVAR_BOOL
#undef GK_CVAR_BOOL_CB
}
