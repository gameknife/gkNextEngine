#pragma once
#include "Engine/Assets/GPU/UniformBuffer.hpp"

#include "Engine/Assets/Core/Model.hpp"

namespace Runtime::Config
{

struct UserSettings final
{
    int32_t RendererType;
    
    // Scene
    int SceneIndex {};
    float LDrawLduToWorldScale = 0.02f;
    float ScadToWorldScale = 1.0f;

    // Renderer
    int32_t NumberOfSamples = 2;
    uint32_t NumberOfBounces;
    uint32_t MaxNumberOfBounces;
    bool ProgressiveRender = false;
    bool ExitAfterFirst = false;
    uint32_t PresentMode = 3;
    uint32_t SuperResolution = 5;
    int32_t UpscalerType = 4;
    float NativeTAAUHistoryWeight = 0.97f;
    float NativeTAAUSharpness = 0.25f;
    bool NativeTAAULowQuality = false;
    float FsrShadingChangeScale = 0.40f;
    float FsrVelocityFactor = 0.35f;
    bool TemporalUpscalerPostFilter = false;
    uint32_t TemporalUpscalerPostFilterPasses = 3;
    float TemporalUpscalerPostFilterStrength = 0.65f;
    float TemporalUpscalerPostFilterLumaSigma = 0.10f;
    float TemporalUpscalerFireflySigma = 2.5f;
    bool ComposeFireflyClamp = true;
    // Owen-scrambled Sobol (instead of PCG) for the path tracer's first bounce.
    bool SobolSampling = true;
    // Process.DisocclusionFilter: spatial filter on pixels whose upscaler history is younger than
    // DisocclusionFilterFrames (RT_HISTORY_AGE). Off = the pass does not run at all.
    bool DisocclusionFilter = true;
    uint32_t DisocclusionFilterFrames = 20;
    uint32_t DisocclusionFilterPasses = 5;
    // Also filter RT_SINGLE_SPECULAR on glossy (roughness > 0.15) surfaces.
    bool DisocclusionFilterSpecular = true;
    bool FrameGeneration = false;
    uint32_t FrameGenerationMultiplier = 2;
    uint32_t FrameGenerationFrameLimitFps = 0;
    uint32_t UpscalerJitterFrames = 16;
    bool UpscalerJitterInvertY = false;
    bool CheckerboardRendering = false;

    // Frame pacing. Under a vsync present mode the interval a frame is on screen for is the display
    // period, not the wall-clock gap between two CPU frames; the two only agree while the
    // presentation path releases swapchain images one per vblank. See Runtime::FFramePacer.
    bool FramePacing = true;
    bool FramePacingLimitBurst = true;

    // Wireframe overlay (show.wireframe). The pass draws the soft-mesh expanded primitive stream,
    // so it shows exactly the geometry that survived culling, at the LOD it was drawn with.
    bool WireframeXRay = false;
    uint32_t WireframeColorMode = 0; // 0 = uniform, 1 = tint by LOD level

    // Camera
    int CameraIdx;
    float CameraFarPlane = Assets::defaultCameraFarPlane;

    // Profiler
    float HeatmapScale;

    // UI
    bool ShowOverlay;
    bool BorderlessFullscreen = false;

    // Performance
    // History age below which a pixel is treated as disoccluded (RT_HISTORY_AGE).
    uint32_t TemporalFrames;
    uint32_t LowHistorySampleScale = 4;

    // SwModernNoAmbient screen-space sky occlusion.
    bool GTAOEnable = true;
    int GTAOQuality = 1;
    float GTAORadius = 1.0f;
    float GTAOStrength = 1.0f; // master sky-occlusion strength

    // Projected pixel extent at or above which a proxy draws at LOD0; each further level halves it.
    // 0 pins everything to LOD0, which is the A/B baseline for measuring what LOD actually buys.
    float LodBaseThreshold = 64.0f;
    // Multiplier applied to LodBaseThreshold for the sun shadow cascades. >1 makes shadows drop to
    // coarser levels sooner than the main view, which is safe because a cascade only needs the
    // silhouette, not surface detail.
    //
    // Defaults to 1 (same policy as the main view) because that is what was measured: in the scenes
    // available here the cascades already resolve to the coarsest level at the main-view threshold,
    // so raising this changes nothing. It is a knob for content that is not represented yet -- high
    // poly assets shadowed at close range, where a cascade would otherwise hold LOD0.
    float LodShadowThresholdScale = 1.0f;
    // Sun CSM: view distance the four cascades cover, and the logarithmic share of the split
    // spacing. Higher lambda pulls cascade 0 closer to the camera and sharpens near shadows.
    float SunShadowDistance = Assets::defaultSunShadowDistance;
    float SunShadowSplitLambda = Assets::defaultSunShadowSplitLambda;
    bool SunShadowLowQuality = false;
    // Hardware ray tracing traces each instance at the level the main view picked for it, so a
    // primary hit from the visibility buffer lies exactly on the traced surface. Off pins every
    // TLAS instance to LOD0 (the reference for what traced LOD costs or saves).
    bool RayTracingLod = true;
    // Extra levels the traced proxy drops below that choice: a coarser "RT proxy" for shadows, GI
    // and reflections. 0 keeps traced and rasterised geometry identical in the main view; above
    // that, primary origins are reconciled onto the coarser proxy before any ray leaves them.
    uint32_t RayTracingLodBias = 0;
    float GTAOThickness = 0.5f;
    int GTAODebugMode = 0;
    bool LightObjectScreenSpaceShadow = false;
    float LightObjectShadowDistance = 6.0f;
    uint32_t LightObjectMaxShadowedLights = 2;
    uint32_t LightObjectShadowSteps = 12;
    bool LightObjectVoxelShadow = true;
    bool ScreenSpaceReflections = true;
    uint32_t ScreenSpaceReflectionSteps = 32;
    float ScreenSpaceReflectionMaxRoughness = 0.6f;

    // Cascaded world-space light grid. 0 cascades disables it: every light query falls back to the
    // global CDF, which restores the pre-grid behaviour exactly.
    int LightGridCascadeCount = 3;
    float LightGridBaseCellSize = 2.0f;
    float LightGridCullThreshold = 1.0e-4f;

    // Master switch for the procedural atmosphere, independent of the per-scene
    // EnvironmentSetting::AtmosphereEnabled. Turning it off makes the params address zero, which is
    // the one condition every atmosphere shader already tests, so every consumer falls back to the
    // legacy IBL sky in the same frame. It exists so a driver that mishandles the LUT path can be
    // worked around at runtime instead of by commenting the shader out again.
    bool AtmosphereEnable = true;
    float AtmosphereSkyViewLutScale = 1.0f;
    int AtmosphereDebugMode = 0;
    bool AtmosphereVolumetricShadow = false;
    bool AtmosphereLowQuality = false;

    bool HdrOutput = true;
    float HdrPaperWhiteNit = 0.f;
    float PaperWhiteNit;
    bool AutoExposure = false;
    float AutoExposureTargetLuminance = 0.18f;
    float AutoExposureMinEV = -2.0f;
    float AutoExposureMaxEV = 4.0f;
    float AutoExposureSpeedToDark = 1.0f;
    float AutoExposureSpeedToLight = 3.0f;
    float AutoExposureCompensationEV = 0.0f;
    bool BloomEnable = false;
    bool BloomLowQuality = false;
    float BloomIntensity = 0.18f;
    float BloomThreshold = 1.15f;
    float BloomAnamorphicIntensity = 0.0f;
    int32_t TonemapOperator = 0; // 0 = GT, 1 = AgX, 2 = ACES
    float PostVignette = 0.0f;
    float PostHalation = 0.0f;
    float PostChromaticAberration = 0.0f;
    float PostFilmGrain = 0.0f;
    float PostSharpen = 0.0f;
    float PostLensDirt = 0.0f;
    bool PostDither = false;
    bool DepthOfFieldEnable = false;
    bool DepthOfFieldLowQuality = false;
    float DepthOfFieldAnamorphicSqueeze = 1.0f;
    float DepthOfFieldMaxCoC = 14.0f;
    bool MotionBlurEnable = false;
    float MotionBlurShutterMs = 8.3f;
    float MotionBlurMaxPixels = 24.0f;

    bool TickPhysics = true;
    bool TickAnimation = true;
    float SceneEpsilonScale = 1.0f;
    float AmbientCubeUnit = 0.25f;
    float AmbientCubeOffsetX = 0.0f;
    float AmbientCubeOffsetY = 0.0f;
    float AmbientCubeOffsetZ = 0.0f;
    int AmbientCubeCascadeCount = 3;
    float AmbientCubeCascadeRatio = 2.0f;
    // 0 = every cascade anchored on the world lattice origin; 1 = fit the cascades to the scene
    // (adaptive ratio, coarsest cascade covering the map). See FAmbientCascadeLayout.
    bool AmbientCubeFollow = false;
    bool AmbientCubeDynamicUpdate = true;
#if IOS || ANDROID
    uint32_t AmbientCubeBrickCacheMB = 64;
#else
    uint32_t AmbientCubeBrickCacheMB = 256;
#endif
    float AmbientCubePoolBrickRatio = 0.5f;
    uint32_t AmbientCubeBakeTargetFps = 60;
    // Bake passes a probe needs before interpolation uses it; 0 uses every allocated probe.
    uint32_t AmbientCubePublishPasses = 4;
    int AmbientCubeDebugView = 0;
    uint32_t AmbientCubeBlendCells = 8;
    bool AmbientCubeDiskCache = true;
    // Multiplier on the indirect term only (SHARC cache hit + ambient-cube path terminal).
    // 1 = physically accumulated GI; raise it to lift bounce light without touching direct/sky.
    float IndirectIntensity = 1.0f;
    // Per-order weight on bounces past the first, so once-bounced sunlight and multi-bounce
    // fill can be dialed independently. SHARC (PathTracing) only. 1 = physical.
    float MultiBounceIntensity = 1.0f;
    bool StreamHDRTextures = true;
    // Required by NextEngine::IsEffectiveSharcEnabled; Android still overrides this to false.
    bool SharcEnable = true;
    uint32_t SharcEntriesPow2 = 21;
    float SharcUpdateSampleRatio = 0.25f;
    int SharcDebugMode = 0;
    uint32_t SharcQueryMinBounce = 1;
    // PathTracing as a comparison reference rather than a realtime renderer (r.pt.reference).
    bool PathTracingReference = false;
    float SharcQueryRoughnessMin = 0.35f;
    float SharcSceneScale = 100.0f;
    float SharcLevelBias = 0.0f;
    float SharcRadianceScale = 1000.0f;
    uint32_t SharcAccumulatedFrameMax = 64;
    uint32_t SharcResponsiveFrameMax = 8;
    uint32_t SharcStaleFrameMax = 180;
    // PathTracing/SoftwareTracing ReSTIR DI (docs/designs/pathtracing-restir-design.md)
    bool RestirEnable = false;
    uint32_t RestirCandidates = 8;
    bool RestirTemporal = true;
    uint32_t RestirMClamp = 160;
    bool RestirSpatial = true;
    uint32_t RestirSpatialSamples = 5;
    float RestirSpatialRadius = 16.0f;
    int RestirDebugMode = 0;
};

}
