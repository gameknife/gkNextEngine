import Shader.Bindless;
import Shader.PathTracing;
import Shader.SurfaceBuffer;
import Shader.ShadingScheduler;
#include "common/PreProcessor.slang"
#include "common/SwModernShading.slang"
#include "common/ShadingBucket.slang"

// Emissive shading bucket shared by the SoftwareModern family. Emitted radiance is absolute, so this
// kernel reads one plane of the surface and stores. Full rate, for the same reason as Background.
// It also says whether the emitter belongs to a registered light, which the reflection pass must
// not reflect a second time.

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 Gid : SV_GroupID, uint3 GTid : SV_GroupThreadID)
{
    const uint viewBase = Bindless.GetGpuscene().CustomData0;

    int2 pixel;
    if (!ResolveBucketPixel(Scheduler.kBucketEmissive, Gid, GTid, pixel))
    {
        return;
    }

    let Camera = Bindless.GetGpuscene().Camera[0];
    const float3 position = Surface.ReconstructPosition(Camera.ProjectionInverse, Camera.ModelViewInverse,
                                                        pixel, Surface.Dimensions(viewBase),
                                                        Surface.LoadDepth(viewBase, pixel));
    const bool registered = Common.IsRegisteredEmitterMaterial(position, Surface.LoadMaterialId(viewBase, pixel));
    StoreSwModernShadingOutput(pixel, ShadeSwModernEmissive(Surface.LoadAlbedo(viewBase, pixel), registered));
}
