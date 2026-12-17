import Shader.Bindless;
import Shader.PathTracing;
import Shader.SurfaceBuffer;
import Shader.ShadingScheduler;
#include "common/PreProcessor.slang"
#include "common/SwModernShading.slang"
#include "common/ShadingBucket.slang"

// Standard shading bucket for SoftwareModernNoAmbient: deferred raster lighting with the sky IBL
// as the only indirect light.
//
// Dispatched indirectly over the tiles the classification assigned to Scheduler.kBucketStandard.
// It contains no miss branch and no emissive branch - those are separate kernels now - and it has
// no idea whether the frame is running at full or checkerboard rate.

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 Gid : SV_GroupID, uint3 GTid : SV_GroupThreadID)
{
    int2 pixel;
    if (!ResolveBucketPixel(Scheduler.kBucketStandard, Gid, GTid, pixel))
    {
        return;
    }

    FSkyIndirect indirect;
    ShadeSwModernStandardPixel(pixel, indirect);
}
