// Scalar-backend checks of the neural MLP (src/Tests/Test_NeuralMlp.cpp). The network has the NRC shape,
// 32 -> 64 -> 64 -> 64 -> 16, and learns f(x, y) = sin(pi x) cos(pi y) on [-1, 1]^2 from its first
// output. Mode picks the pass:
//   0 Evaluate      one thread per point: float2 points in, 16 outputs per point out
//   1 TrainStep     one thread per fresh random sample: forward, loss, backward; gradients accumulate,
//                   and the summed loss lands in Output[Step]
//   2 Adam          one thread per parameter; clears the gradient it consumed
//   3 LossGradient  one thread per point: 3 predictions and 3 targets in; the autodiff gradient, the
//                   loss at prediction +/- h per channel with the reference held, and h out

import Shader.Neural;

typealias Network = ScalarMlp<32, 64, 3, 16>;

static const uint modeEvaluate = 0;
static const uint modeTrainStep = 1;
static const uint modeAdam = 2;
static const uint modeLossGradient = 3;

static const int frequencies = 8;
static const int lossChannels = 3;
static const float pi = 3.14159265358979;

struct PushConsts
{
    // Unified push-constant header (offset 0..15), see ZeroBindCustomPushConstantPipeline.
    uint _ViewHdr_SwapChainIndex;
    uint _ViewHdr_CustomData0;
    uint _ViewHdr_CustomData1;
    uint _ViewHdr_CustomData2;

    uint Mode;
    // Points, samples or parameters, by mode.
    uint Count;
    // 1-based training step: varies the samples and drives Adam's bias correction.
    uint Step;
    uint Seed;
    float LearningRate;
    float Beta1;
    float Beta2;
    float Epsilon;
    float GradientScale;
    uint Pad0;
    uint Pad1;
    uint Pad2;
    uint64_t ParamsAddress;
    uint64_t GradientsAddress;
    // First moments, then second moments, Network.ParamCount each.
    uint64_t MomentsAddress;
    uint64_t InputAddress;
    uint64_t OutputAddress;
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

// sin and cos of x and y at pi * 2^k, k = 0 .. 7: 32 features.
void Encode(float2 point, out float features[32])
{
    for (int k = 0; k < frequencies; ++k)
    {
        const float frequency = pi * float(1 << k);
        features[4 * k + 0] = sin(frequency * point.x);
        features[4 * k + 1] = cos(frequency * point.x);
        features[4 * k + 2] = sin(frequency * point.y);
        features[4 * k + 3] = cos(frequency * point.y);
    }
}

float Target(float2 point)
{
    return sin(pi * point.x) * cos(pi * point.y);
}

void Evaluate(uint index)
{
    if (index >= pushConsts.Count)
    {
        return;
    }
    float* params = (float*)pushConsts.ParamsAddress;
    const float2 point = ((float2*)pushConsts.InputAddress)[index];
    float features[32];
    Encode(point, features);
    float output[16];
    Network.Evaluate(params, features, output);
    float* outputs = (float*)pushConsts.OutputAddress;
    for (int o = 0; o < 16; ++o)
    {
        outputs[index * 16 + o] = output[o];
    }
}

// No early return: every lane takes part in the wave sums of the gradient accumulation, and a lane
// past the batch contributes zero.
void TrainStep(uint index)
{
    float* params = (float*)pushConsts.ParamsAddress;
    float* gradients = (float*)pushConsts.GradientsAddress;
    const bool active = index < pushConsts.Count;

    uint rng = Pcg(pushConsts.Seed ^ Pcg(pushConsts.Step ^ Pcg(index)));
    float2 point;
    point.x = NextUniform(rng) * 2.0 - 1.0;
    point.y = NextUniform(rng) * 2.0 - 1.0;

    float features[32];
    Encode(point, features);
    Network.Trace trace;
    float output[16];
    Network.Forward(params, features, trace, output);

    float prediction[1] = { output[0] };
    float target[1] = { Target(point) };
    float dPrediction[1];
    const float loss = RelativeL2LossBackward<1>(prediction, target, dPrediction);

    float dOutput[16];
    for (int o = 0; o < 16; ++o)
    {
        dOutput[o] = 0.0;
    }
    dOutput[0] = active ? dPrediction[0] : 0.0;
    float dInput[32];
    Network.Backward(params, gradients, features, trace, dOutput, dInput);

    AccumulateGradient((float*)pushConsts.OutputAddress, int(pushConsts.Step), active ? loss : 0.0);
}

void Adam(uint index)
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
    float secondMoment = moments[Network.ParamCount + index];
    AdamStep(parameter, firstMoment, secondMoment, gradients[index], settings);
    params[index] = parameter;
    moments[index] = firstMoment;
    moments[Network.ParamCount + index] = secondMoment;
    gradients[index] = 0.0;
}

void LossGradient(uint index)
{
    if (index >= pushConsts.Count)
    {
        return;
    }
    float* input = (float*)pushConsts.InputAddress + index * 2 * lossChannels;
    float prediction[lossChannels];
    float target[lossChannels];
    for (int c = 0; c < lossChannels; ++c)
    {
        prediction[c] = input[c];
        target[c] = input[lossChannels + c];
    }

    float gradient[lossChannels];
    RelativeL2LossBackward<lossChannels>(prediction, target, gradient);

    float* output = (float*)pushConsts.OutputAddress + index * 4 * lossChannels;
    for (int c = 0; c < lossChannels; ++c)
    {
        // The loss is quadratic in the prediction once the reference is held, so a central difference
        // is exact up to rounding and h can be large enough to keep rounding small.
        const float h = 1e-2 * max(1.0, abs(prediction[c]));
        float plus[lossChannels] = prediction;
        float minus[lossChannels] = prediction;
        plus[c] += h;
        minus[c] -= h;
        output[c] = gradient[c];
        output[lossChannels + c] = RelativeL2Loss<lossChannels>(plus, target, prediction);
        output[2 * lossChannels + c] = RelativeL2Loss<lossChannels>(minus, target, prediction);
        output[3 * lossChannels + c] = h;
    }
}

[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    const uint index = dispatchThreadId.x;
    switch (pushConsts.Mode)
    {
    case modeEvaluate:
        Evaluate(index);
        break;
    case modeTrainStep:
        TrainStep(index);
        break;
    case modeAdam:
        Adam(index);
        break;
    case modeLossGradient:
        LossGradient(index);
        break;
    default:
        break;
    }
}
