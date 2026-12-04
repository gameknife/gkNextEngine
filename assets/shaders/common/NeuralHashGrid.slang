implementing Neural;

// Multiresolution hash-grid input encoding (instant-ngp; docs/designs/neural-radiance-cache-design.md §6):
// Levels grids over world space, cell size shrinking geometrically from level to level, each grid
// hashed into its own table of two-feature entries. A point's features at a level are the trilinear
// interpolation of the entries at the 8 corners of its cell.
//
// The table is trained along with the network. Encode is [Differentiable] in the table only: the point
// is no_diff, so the trilinear weights are constants and the gradient of a feature is its weight. The
// backward pass is not written by hand: Backward runs bwd_diff(Encode), and the custom derivative of the
// table read accumulates each entry's gradient into the gradient table.

// Where the table is and how it is laid out. Level l owns entries l * (tableMask + 1) ..; entry e's two
// features are floats 2e and 2e + 1. The gradient table has the same layout.
public struct HashGridParams
{
    public float* table;
    public float* gradients;
    // Entries per level minus one; entries per level is a power of two.
    public uint tableMask;
    // Cells per metre at level 0 (one over the coarsest cell size).
    public float coarsestScale;
    // Ratio of the scales of consecutive levels, (coarsest cell / finest cell)^(1 / (Levels - 1)).
    public float levelGrowth;
}

// Spatial hash of instant-ngp: one prime per axis (1 for x), XOR, low bits. Negative cells wrap as uint.
public uint HashGridEntry(HashGridParams grid, int level, int3 cell)
{
    const uint3 c = uint3(cell);
    const uint hash = c.x ^ (c.y * 2654435761u) ^ (c.z * 805459861u);
    return uint(level) * (grid.tableMask + 1) + (hash & grid.tableMask);
}

// A table read whose derivative is an accumulation into the gradient table. Many threads hit the same
// entries, coarse levels most, so the accumulation is atomic.
[BackwardDerivative(LoadHashGridFeatureBackward)]
float LoadHashGridFeature(HashGridParams grid, uint index)
{
    return grid.table[index];
}

void LoadHashGridFeatureBackward(HashGridParams grid, uint index, float dValue)
{
    InterlockedAdd(grid.gradients[index], dValue);
}

public struct HashGridEncoding<let Levels : int>
{
    public static const int FeatureCount = 2 * Levels;

    [Differentiable]
    public static void Encode(no_diff HashGridParams grid, no_diff float3 position, out float2 features[Levels])
    {
        float scale = grid.coarsestScale;
        [ForceUnroll]
        for (int level = 0; level < Levels; ++level)
        {
            const float3 scaled = position * scale;
            const float3 cellFloor = floor(scaled);
            const float3 t = scaled - cellFloor;
            const int3 cell = int3(cellFloor);

            float2 sum = float2(0.0);
            [ForceUnroll]
            for (int corner = 0; corner < 8; ++corner)
            {
                const int3 offset = int3(corner & 1, (corner >> 1) & 1, corner >> 2);
                const float weight = AxisWeight(offset.x, t.x) * AxisWeight(offset.y, t.y) * AxisWeight(offset.z, t.z);
                const uint entry = HashGridEntry(grid, level, cell + offset);
                sum.x += weight * LoadHashGridFeature(grid, 2 * entry);
                sum.y += weight * LoadHashGridFeature(grid, 2 * entry + 1);
            }
            features[level] = sum;
            scale *= grid.levelGrowth;
        }
    }

    // Accumulates the table gradient for the feature gradient dFeatures into grid.gradients.
    public static void Backward(HashGridParams grid, float3 position, float2 dFeatures[Levels])
    {
        bwd_diff(Encode)(grid, position, dFeatures);
    }

    // Trilinear weight along one axis: t towards the upper corner, 1 - t towards the lower.
    static float AxisWeight(int upper, float t)
    {
        return upper != 0 ? t : 1.0 - t;
    }
}
