// Cooperative-vector checks of the neural MLP (src/Tests/Test_NeuralMlp.cpp). The task, the modes and
// the push constants are in common/NeuralMlpTest.slang. Only loaded where SupportsNeuralShading().

import Shader.Neural;

#include "common/NeuralMlpTest.slang"

typealias Network = CoopVecMlp<testInputs, testHidden, testHiddenLayers, testOutputs>;

// At TableAddress; mirrored by FNeuralNetworkTable in the test.
struct NetworkTable
{
    // fp16 InferencingOptimal matrices, for Evaluate.
    CoopVecMlpWeights inference;
    // fp16 TrainingOptimal matrices, for TrainStep. Both share the packed fp16 biases.
    CoopVecMlpWeights training;
    CoopVecMlpGradients gradients;
};

NetworkTable LoadTable()
{
    return *(NetworkTable*)pushConsts.TableAddress;
}

CoopVec<half, testInputs> EncodeHalf(float2 point)
{
    float features[testInputs];
    Encode(point, features);
    CoopVec<half, testInputs> input;
    [ForceUnroll]
    for (int i = 0; i < testInputs; ++i)
    {
        input[i] = half(features[i]);
    }
    return input;
}

void Evaluate(uint index)
{
    if (index >= pushConsts.Count)
    {
        return;
    }
    const NetworkTable table = LoadTable();
    const float2 point = ((float2*)pushConsts.InputAddress)[index];
    const CoopVec<half, testOutputs> output = Network.Evaluate(table.inference, EncodeHalf(point));
    float* outputs = (float*)pushConsts.OutputAddress;
    [ForceUnroll]
    for (int o = 0; o < testOutputs; ++o)
    {
        outputs[index * testOutputs + o] = float(output[o]);
    }
}

// No early return: a lane past the batch contributes a zero loss gradient, and every lane takes part
// in the wave sum of the loss.
void TrainStep(uint index)
{
    const NetworkTable table = LoadTable();
    const bool active = index < pushConsts.Count;
    const float2 point = TrainingPoint(index);
    const CoopVec<half, testInputs> input = EncodeHalf(point);

    Network.Trace trace;
    const CoopVec<half, testOutputs> output = Network.Forward(table.training, input, trace);

    float prediction[1] = { float(output[0]) };
    float target[1] = { Target(point) };
    float dPrediction[1];
    const float loss = RelativeL2LossBackward<1>(prediction, target, dPrediction);

    CoopVec<half, testOutputs> dOutput = CoopVec<half, testOutputs>(half(0.0));
    dOutput[0] = half(active ? dPrediction[0] : 0.0);
    Network.Backward(table.training, table.gradients, input, trace, dOutput);

    AccumulateGradient((float*)pushConsts.OutputAddress, int(pushConsts.Step), active ? loss : 0.0);
}

void PackBias(uint index)
{
    if (index >= pushConsts.Count)
    {
        return;
    }
    const NetworkTable table = LoadTable();
    Network.PackBias((float*)pushConsts.ParamsAddress, (half*)table.training.biases, int(index));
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
    case modePackBias:
        PackBias(index);
        break;
    default:
        break;
    }
}
