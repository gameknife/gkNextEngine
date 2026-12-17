import Shader.Bindless;
import Shader.PathTracing;
import Shader.SurfaceBuffer;
import Shader.ShadingScheduler;
#include "common/PreProcessor.slang"
#include "common/ShaderClock.slang"
#include "common/SwModernShading.slang"
#include "common/ShadingBucket.slang"

// Standard shading bucket for SoftwareModern: the same deferred raster lighting as
// SoftwareModernNoAmbient (CSM sun, finite lights, GGX), with the ambient-cube probes as the
// indirect light instead of the bare sky. Every term is evaluated once, deterministically, so the
// renderer needs neither a sample budget nor a denoiser - that is what separates it from
// SoftwareTracing, which traces the indirect light it gets from the same probes.

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 Gid : SV_GroupID, uint3 GTid : SV_GroupThreadID)
{
    int2 pixel;
    if (!ResolveBucketPixel(Scheduler.kBucketStandard, Gid, GTid, pixel))
    {
        return;
    }

    START_SHADERCLOCK()
    let Camera = Bindless.GetGpuscene().Camera[0];
    const uint viewBase = Bindless.GetGpuscene().CustomData0;

    float4 debugViewColor;
    const float3 position = Surface.ReconstructPosition(
        Camera.ProjectionInverse, Camera.ModelViewInverse, pixel, Surface.Dimensions(viewBase),
        Surface.LoadDepth(viewBase, pixel));
    if (TryAmbientCubeDebugView(position, debugViewColor))
    {
        Bindless.GetViewStorageTexture<float4>(Bindless.RT_SINGLE_DIFFUSE).Store(pixel, debugViewColor);
        Bindless.GetViewStorageTexture<float4>(Bindless.RT_AMBIENT).Store(pixel, float4(0, 0, 0, 0));
        END_SHADERCLOCK(pixel)
        return;
    }

    FAmbientCubeIndirect indirect;
    indirect.SurfaceOffsetCells = 1.0f;
    ShadeSwModernStandardPixel(pixel, indirect);
    END_SHADERCLOCK(pixel)
}
