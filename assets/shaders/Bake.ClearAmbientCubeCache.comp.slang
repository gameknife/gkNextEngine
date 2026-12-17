import Shader.Bindless;
import Shader.PathTracing;

// A cleared probe holds no bounce and sees all of the sky: consumers add the sky through the
// visibility bytes (AmbientCube.slang), so an unbaked probe already reads as open sky.
[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint idx = DTid.x;
    // CustomData0 = cube-pool element count.
    uint cubeTotal = Bindless.GetGpuscene().CustomData0;

    AmbientCube* Cubes = Bindless.GetGpuscene().Cubes;

    if (idx < cubeTotal)
    {
        Cubes[idx].PosZ = 0;
        Cubes[idx].NegZ = 0;
        Cubes[idx].PosY = 0;
        Cubes[idx].NegY = 0;
        Cubes[idx].PosX = 0;
        Cubes[idx].NegX = 0;
        Cubes[idx].SunDirect = 0;
        Cubes[idx].SkyEmissiveDirect = 0;
        Cubes[idx].SkyVisibilityPZNZPYNY = PackBytes(uint4(255u, 255u, 255u, 255u));
        Cubes[idx].SkyVisibilityPXNXS0S1 = PackBytes(uint4(255u, 255u, 0u, 0u));
    }
}
