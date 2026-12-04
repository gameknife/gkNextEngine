// Shared by the neural MLP test shaders (Util.NeuralMlpTestScalar / Util.NeuralMlpTest.comp.slang, driven
// by src/Tests/Test_NeuralMlp.cpp): the task, its sampling and encoding, the push constants and the
// optimizer pass. Both backends use the flat fp32 parameter layout, so Adam is the same pass.
//
// The task: the NRC-shaped network, 32 -> 64 -> 64 -> 64 -> 16, learns f(x, y) = sin(pi x) cos(pi y)
// on [-1, 1]^2 from its first output, with sin / cos features of x and y at 8 frequencies as input.
// Modes:
//   0 Evaluate      one thread per point: float2 points in, 16 outputs per point out
//   1 TrainStep     one thread per fresh random sample: forward, loss, backward; gradients accumulate,
//                   and the summed loss lands in Output[Step]
//   2 Adam          one thread per parameter (Count = parameter count); clears the gradient it consumed
//   3 LossGradient  scalar only, one thread per point: 3 predictions and 3 targets in; the autodiff
//                   gradient, the loss at prediction +/- h per channel with the reference held, and h out
//   4 PackBias      cooperative vectors only, one thread per bias: fp32 parameters -> fp16 biases
//   5 HashGridEncode    scalar only, one thread per point: the hash-grid features of the point, with the
//                       table at Params
//   6 HashGridBackward  scalar only, one thread per point: accumulates the table gradient for the
//                       point's feature gradient into Gradients
// Both hash-grid modes read hashGridRowFloats floats per point: the position (3), a pad, and the
// feature gradient (hashGridFeatureCount), which Encode ignores. Encode writes hashGridFeatureCount
// features per point.

static const uint modeEvaluate = 0;
static const uint modeTrainStep = 1;
static const uint modeAdam = 2;
static const uint modeLossGradient = 3;
static const uint modePackBias = 4;
static const uint modeHashGridEncode = 5;
static const uint modeHashGridBackward = 6;

// The NRC grid (design §6): 10 levels of 2 features.
static const int hashGridLevels = 10;
static const int hashGridFeatureCount = 2 * hashGridLevels;
static const int hashGridRowFloats = 4 + hashGridFeatureCount;

static const int testInputs = 32;
static const int testHidden = 64;
static const int testHiddenLayers = 3;
static const int testOutputs = 16;
static const int testFrequencies = 8;
static const float testPi = 3.14159265358979;

struct PushConsts
{
    // Unified push-constant header (offset 0..15), see ZeroBindCustomPushConstantPipeline.
    uint _ViewHdr_SwapChainIndex;
    uint _ViewHdr_CustomData0;
    uint _ViewHdr_CustomData1;
    uint _ViewHdr_CustomData2;

    uint Mode;
    // Points, samples, parameters or biases, by mode.
    uint Count;
    // 1-based training step: varies the samples and drives Adam's bias correction.
    uint Step;
    uint Seed;
    float LearningRate;
    float Beta1;
    float Beta2;
    float Epsilon;
    float GradientScale;
    // The hash-grid modes' HashGridParams; the table is at Params, its gradient at Gradients.
    uint HashTableMask;
    float HashCoarsestScale;
    float HashLevelGrowth;
    uint64_t ParamsAddress;
    uint64_t GradientsAddress;
    // First moments, then second moments, Count each.
    uint64_t MomentsAddress;
    uint64_t InputAddress;
    uint64_t OutputAddress;
    // Cooperative vectors only: the NetworkTable of Util.NeuralMlpTest.comp.slang.
    uint64_t TableAddress;
};
[[vk::push_constant]] ConstantBuffer<PushConsts> pushConsts;

uint Pcg(uint value)
{
    const uint state = value * 747796405u + 2891336453u;
    const uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float NextUniform(inout uint state)
{
    state = Pcg(state);
    return float(state >> 8) * (1.0 / 16777216.0);
}

// The training sample of this step and thread, uniform on [-1, 1]^2.
float2 TrainingPoint(uint index)
{
    uint rng = Pcg(pushConsts.Seed ^ Pcg(pushConsts.Step ^ Pcg(index)));
    float2 point;
    point.x = NextUniform(rng) * 2.0 - 1.0;
    point.y = NextUniform(rng) * 2.0 - 1.0;
    return point;
}

// sin and cos of x and y at pi * 2^k, k = 0 .. 7: 32 features.
void Encode(float2 point, out float features[testInputs])
{
    for (int k = 0; k < testFrequencies; ++k)
    {
        const float frequency = testPi * float(1 << k);
        features[4 * k + 0] = sin(frequency * point.x);
        features[4 * k + 1] = cos(frequency * point.x);
        features[4 * k + 2] = sin(frequency * point.y);
        features[4 * k + 3] = cos(frequency * point.y);
    }
}

float Target(float2 point)
{
    return sin(testPi * point.x) * cos(testPi * point.y);
}

void AdamPass(uint index)
{
    if (index >= pushConsts.Count)
    {
        return;
    }
    float* params = (float*)pushConsts.ParamsAddress;
    float* gradients = (float*)pushConsts.GradientsAddress;
    float* moments = (float*)pushConsts.MomentsAddress;

    AdamSettings settings;
    settings.learningRate = pushConsts.LearningRate;
    settings.beta1 = pushConsts.Beta1;
    settings.beta2 = pushConsts.Beta2;
    settings.epsilon = pushConsts.Epsilon;
    settings.gradientScale = pushConsts.GradientScale;
    settings.step = pushConsts.Step;

    float parameter = params[index];
    float firstMoment = moments[index];
    float secondMoment = moments[pushConsts.Count + index];
    AdamStep(parameter, firstMoment, secondMoment, gradients[index], settings);
    params[index] = parameter;
    moments[index] = firstMoment;
    moments[pushConsts.Count + index] = secondMoment;
    gradients[index] = 0.0;
}
