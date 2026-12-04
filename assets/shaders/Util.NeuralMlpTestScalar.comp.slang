// Scalar-backend checks of the neural MLP (src/Tests/Test_NeuralMlp.cpp). The task, the modes and the
// push constants are in common/NeuralMlpTest.slang.

import Shader.Neural;

#include "common/NeuralMlpTest.slang"

typealias Network = ScalarMlp<testInputs, testHidden, testHiddenLayers, testOutputs>;

static const int lossChannels = 3;

void Evaluate(uint index)
{
    if (index >= pushConsts.Count)
    {
        return;
    }
    float* params = (float*)pushConsts.ParamsAddress;
    const float2 point = ((float2*)pushConsts.InputAddress)[index];
    float features[testInputs];
    Encode(point, features);
    float output[testOutputs];
    Network.Evaluate(params, features, output);
    float* outputs = (float*)pushConsts.OutputAddress;
    for (int o = 0; o < testOutputs; ++o)
    {
        outputs[index * testOutputs + o] = output[o];
    }
}

// No early return: every lane takes part in the wave sums of the gradient accumulation, and a lane
// past the batch contributes zero.
void TrainStep(uint index)
{
    float* params = (float*)pushConsts.ParamsAddress;
    float* gradients = (float*)pushConsts.GradientsAddress;
    const bool active = index < pushConsts.Count;
    const float2 point = TrainingPoint(index);

    float features[testInputs];
    Encode(point, features);
    Network.Trace trace;
    float output[testOutputs];
    Network.Forward(params, features, trace, output);

    float prediction[1] = { output[0] };
    float target[1] = { Target(point) };
    float dPrediction[1];
    const float loss = RelativeL2LossBackward<1>(prediction, target, dPrediction);

    float dOutput[testOutputs];
    for (int o = 0; o < testOutputs; ++o)
    {
        dOutput[o] = 0.0;
    }
    dOutput[0] = active ? dPrediction[0] : 0.0;
    float dInput[testInputs];
    Network.Backward(params, gradients, features, trace, dOutput, dInput);

    AccumulateGradient((float*)pushConsts.OutputAddress, int(pushConsts.Step), active ? loss : 0.0);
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
        AdamPass(index);
        break;
    case modeLossGradient:
        LossGradient(index);
        break;
    default:
        break;
    }
}
