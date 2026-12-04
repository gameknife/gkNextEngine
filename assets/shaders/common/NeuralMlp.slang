implementing Neural;

// Multilayer perceptron for neural shading (docs/designs/neural-radiance-cache-design.md §6, §10):
// In -> Hidden x HiddenLayers -> Out, ReLU on the hidden layers and a linear output, trained with the
// relative L2 loss and element-wise Adam.
//
// Parameters are one flat fp32 array: layer after layer, each layer's row-major weight matrix (Out rows
// of In) followed by its bias. That is the authoritative layout. Gradients and the Adam moments use the
// same layout, so the optimizer never needs to know where one layer ends.
//
// ScalarMlp is the reference backend. It runs anywhere with fp32 buffer atomics, checks the
// cooperative-vector backend and measures what the tensor cores buy; it is not a shipping path.

// Adds one thread's contribution to a gradient that every thread of the dispatch shares. The wave sums
// first, so a parameter takes one atomic per wave rather than one per thread.
public void AccumulateGradient(float* gradients, int index, float value)
{
    const float waveSum = WaveActiveSum(value);
    if (WaveIsFirstLane())
    {
        InterlockedAdd(gradients[index], waveSum);
    }
}

// One dense layer, output = W * input + b, on scalar fp32 arithmetic.
public struct ScalarDense<let In : int, let Out : int>
{
    public static const int ParamCount = In * Out + Out;

    public static void Forward(float* params, float input[In], out float output[Out])
    {
        for (int o = 0; o < Out; ++o)
        {
            float sum = params[In * Out + o];
            for (int i = 0; i < In; ++i)
            {
                sum += params[o * In + i] * input[i];
            }
            output[o] = sum;
        }
    }

    // gradients += dOutput * input^T for W and dOutput for b; dInput = W^T * dOutput.
    public static void Backward(float* params, float* gradients, float input[In], float dOutput[Out],
                                out float dInput[In])
    {
        for (int i = 0; i < In; ++i)
        {
            dInput[i] = 0.0;
        }
        for (int o = 0; o < Out; ++o)
        {
            const float d = dOutput[o];
            for (int i = 0; i < In; ++i)
            {
                AccumulateGradient(gradients, o * In + i, d * input[i]);
                dInput[i] += params[o * In + i] * d;
            }
            AccumulateGradient(gradients, In * Out + o, d);
        }
    }
}

public struct ScalarMlp<let In : int, let Hidden : int, let HiddenLayers : int, let Out : int>
{
    typealias InputLayer = ScalarDense<In, Hidden>;
    typealias HiddenLayer = ScalarDense<Hidden, Hidden>;
    typealias OutputLayer = ScalarDense<Hidden, Out>;

    static const int outputLayerOffset = InputLayer.ParamCount + (HiddenLayers - 1) * HiddenLayer.ParamCount;
    public static const int ParamCount = outputLayerOffset + OutputLayer.ParamCount;

    // What Forward keeps for Backward: every hidden layer's activations, after the ReLU.
    public struct Trace
    {
        public float hidden[HiddenLayers][Hidden];
    }

    public static void Forward(float* params, float input[In], out Trace trace, out float output[Out])
    {
        InputLayer.Forward(params, input, trace.hidden[0]);
        Relu(trace.hidden[0]);
        for (int layer = 1; layer < HiddenLayers; ++layer)
        {
            HiddenLayer.Forward(params + HiddenLayerOffset(layer), trace.hidden[layer - 1], trace.hidden[layer]);
            Relu(trace.hidden[layer]);
        }
        OutputLayer.Forward(params + outputLayerOffset, trace.hidden[HiddenLayers - 1], output);
    }

    public static void Evaluate(float* params, float input[In], out float output[Out])
    {
        Trace trace;
        Forward(params, input, trace, output);
    }

    // Accumulates this thread's parameter gradients for the loss gradient dOutput and returns the
    // gradient with respect to the input, which an input encoding with parameters of its own needs.
    public static void Backward(float* params, float* gradients, float input[In], Trace trace,
                                float dOutput[Out], out float dInput[In])
    {
        float dHidden[Hidden];
        OutputLayer.Backward(params + outputLayerOffset, gradients + outputLayerOffset,
                             trace.hidden[HiddenLayers - 1], dOutput, dHidden);
        for (int layer = HiddenLayers - 1; layer >= 1; --layer)
        {
            ReluBackward(trace.hidden[layer], dHidden);
            const int offset = HiddenLayerOffset(layer);
            float dPrevious[Hidden];
            HiddenLayer.Backward(params + offset, gradients + offset, trace.hidden[layer - 1], dHidden, dPrevious);
            dHidden = dPrevious;
        }
        ReluBackward(trace.hidden[0], dHidden);
        InputLayer.Backward(params, gradients, input, dHidden, dInput);
    }

    // Offset of the hidden-to-hidden layer that produces hidden[layer], layer >= 1.
    static int HiddenLayerOffset(int layer)
    {
        return InputLayer.ParamCount + (layer - 1) * HiddenLayer.ParamCount;
    }

    static void Relu(inout float values[Hidden])
    {
        for (int i = 0; i < Hidden; ++i)
        {
            values[i] = max(values[i], 0.0);
        }
    }

    // A ReLU passes the gradient where it passed the value; activation is the ReLU's output.
    static void ReluBackward(float activation[Hidden], inout float gradient[Hidden])
    {
        for (int i = 0; i < Hidden; ++i)
        {
            gradient[i] = activation[i] > 0.0 ? gradient[i] : 0.0;
        }
    }
}

// Added to the squared stop-gradient prediction in the relative L2 denominator, so outputs near zero
// do not make the loss blow up. instant-ngp and NRC use the same value.
public static const float relativeL2Epsilon = 1e-2;

// Relative L2 (design §6): (prediction - target)^2 / (sg(prediction)^2 + epsilon), averaged over the N
// channels. reference is the stop-gradient prediction: training passes the prediction itself, the
// finite-difference test holds it fixed while it perturbs the prediction.
[Differentiable]
public float RelativeL2Loss<let N : int>(float prediction[N], no_diff float target[N], no_diff float reference[N])
{
    float sum = 0.0;
    [ForceUnroll]
    for (int c = 0; c < N; ++c)
    {
        const float error = prediction[c] - target[c];
        sum += error * error / (reference[c] * reference[c] + relativeL2Epsilon);
    }
    return sum / float(N);
}

// The relative L2 loss and its gradient with respect to the prediction, by Slang's reverse mode.
public float RelativeL2LossBackward<let N : int>(float prediction[N], float target[N], out float dPrediction[N])
{
    var pair = diffPair(prediction);
    bwd_diff(RelativeL2Loss<N>)(pair, target, prediction, 1.0);
    dPrediction = pair.d;
    return RelativeL2Loss<N>(prediction, target, prediction);
}

public struct AdamSettings
{
    public float learningRate;
    public float beta1;
    public float beta2;
    public float epsilon;
    // Multiplies the accumulated gradient first, e.g. 1 / batch size to train on the mean loss.
    public float gradientScale;
    // 1 on the first step; drives the bias correction of both moments.
    public uint step;
}

// One Adam step for one parameter. The moments start at zero.
public void AdamStep(inout float parameter, inout float firstMoment, inout float secondMoment, float gradient,
                     AdamSettings settings)
{
    const float g = gradient * settings.gradientScale;
    firstMoment = settings.beta1 * firstMoment + (1.0 - settings.beta1) * g;
    secondMoment = settings.beta2 * secondMoment + (1.0 - settings.beta2) * g * g;
    const float step = float(settings.step);
    const float firstUnbiased = firstMoment / (1.0 - pow(settings.beta1, step));
    const float secondUnbiased = secondMoment / (1.0 - pow(settings.beta2, step));
    parameter -= settings.learningRate * firstUnbiased / (sqrt(secondUnbiased) + settings.epsilon);
}

// ---- Cooperative-vector backend --------------------------------------------------------------------
//
// The same network on VK_NV_cooperative_vector (tensor cores): fp16 activations and weights, fp32
// gradient accumulation. Its modules are SPIR-V 1.6 and need SupportsNeuralShading(). Weights live in
// opaque layouts that only vkCmdConvertCooperativeVectorMatrixNV produces (CooperativeVectorMatrixPack
// on the host), converted from the same flat fp32 array the scalar backend uses, so Adam is shared.
// Layer widths must be multiples of 8 so every bias stays 16-byte aligned.

public static const int coopVecMlpMaxLayers = 8;

// Where a network's fp16 weights are: the matrices in one buffer, matrix l at byte offset
// matrixOffsets[l] (CooperativeVectorMatrixPack::Offsets), and the biases packed layer after layer
// (CoopVecMlp.PackBias). The layout the matrices are in is the caller's contract: InferencingOptimal for
// Evaluate, TrainingOptimal for Forward and Backward.
public struct CoopVecMlpWeights
{
    public uint64_t matrices;
    public uint64_t biases;
    public uint matrixOffsets[coopVecMlpMaxLayers];
}

// Where Backward accumulates: the weight gradients as fp32 TrainingOptimal matrices (converted back to
// row-major afterwards), the bias gradients straight into their slots of the flat fp32 gradient array.
public struct CoopVecMlpGradients
{
    public uint64_t matrices;
    public uint64_t flat;
    public uint matrixOffsets[coopVecMlpMaxLayers];
}

public struct CoopVecMlp<let In : int, let Hidden : int, let HiddenLayers : int, let Out : int>
{
    // The flat parameter layout, shared with the scalar backend.
    typealias Flat = ScalarMlp<In, Hidden, HiddenLayers, Out>;
    typealias InputLayer = ScalarDense<In, Hidden>;
    typealias HiddenLayer = ScalarDense<Hidden, Hidden>;
    typealias OutputLayer = ScalarDense<Hidden, Out>;

    public static const int ParamCount = Flat.ParamCount;
    public static const int Layers = HiddenLayers + 1;
    // fp16 biases of every layer, packed.
    public static const int BiasCount = HiddenLayers * Hidden + Out;

    public struct Trace
    {
        public CoopVec<half, Hidden> hidden[HiddenLayers];
    }

    public static CoopVec<half, Out> Evaluate(CoopVecMlpWeights weights, CoopVec<half, In> input)
    {
        var hidden = Relu(DenseInferencing<Hidden, In>(weights, 0, input));
        [ForceUnroll]
        for (int layer = 1; layer < HiddenLayers; ++layer)
        {
            hidden = Relu(DenseInferencing<Hidden, Hidden>(weights, layer, hidden));
        }
        return DenseInferencing<Out, Hidden>(weights, HiddenLayers, hidden);
    }

    public static CoopVec<half, Out> Forward(CoopVecMlpWeights weights, CoopVec<half, In> input, out Trace trace)
    {
        trace.hidden[0] = Relu(DenseTraining<Hidden, In>(weights, 0, input));
        [ForceUnroll]
        for (int layer = 1; layer < HiddenLayers; ++layer)
        {
            trace.hidden[layer] = Relu(DenseTraining<Hidden, Hidden>(weights, layer, trace.hidden[layer - 1]));
        }
        return DenseTraining<Out, Hidden>(weights, HiddenLayers, trace.hidden[HiddenLayers - 1]);
    }

    // Accumulates this thread's parameter gradients for the loss gradient dOutput and returns the
    // gradient with respect to the input.
    public static CoopVec<half, In> Backward(CoopVecMlpWeights weights, CoopVecMlpGradients gradients,
                                             CoopVec<half, In> input, Trace trace, CoopVec<half, Out> dOutput)
    {
        Accumulate<Out, Hidden>(gradients, HiddenLayers, FlatBiasIndex(HiddenLayers), dOutput,
                                trace.hidden[HiddenLayers - 1]);
        var dHidden = Transposed<Hidden, Out>(weights, HiddenLayers, dOutput);
        [ForceUnroll]
        for (int layer = HiddenLayers - 1; layer >= 1; --layer)
        {
            dHidden = ReluBackward(trace.hidden[layer], dHidden);
            Accumulate<Hidden, Hidden>(gradients, layer, FlatBiasIndex(layer), dHidden, trace.hidden[layer - 1]);
            dHidden = Transposed<Hidden, Hidden>(weights, layer, dHidden);
        }
        dHidden = ReluBackward(trace.hidden[0], dHidden);
        Accumulate<Hidden, In>(gradients, 0, FlatBiasIndex(0), dHidden, input);
        return Transposed<In, Hidden>(weights, 0, dHidden);
    }

    // Copies packed bias `index` (0 .. BiasCount - 1) from the flat fp32 parameters to fp16. One thread
    // per bias, after every optimizer step.
    public static void PackBias(float* params, half* biases, int index)
    {
        const int layer = min(index / Hidden, HiddenLayers);
        const int element = index - layer * Hidden;
        biases[index] = half(params[FlatBiasIndex(layer) + element]);
    }

    // Element index of layer's bias in the flat array: the matrix comes first.
    static int FlatBiasIndex(int layer)
    {
        if (layer == 0)
        {
            return In * Hidden;
        }
        // Layers 1 .. HiddenLayers - 1 are Hidden x Hidden; layer HiddenLayers is the Out x Hidden output.
        const int layerStart = InputLayer.ParamCount + (layer - 1) * HiddenLayer.ParamCount;
        return layerStart + Hidden * (layer < HiddenLayers ? Hidden : Out);
    }

    static void* MatrixAddress(CoopVecMlpWeights weights, int layer)
    {
        return (void*)(weights.matrices + weights.matrixOffsets[layer]);
    }

    static void* BiasAddress(CoopVecMlpWeights weights, int layer)
    {
        return (void*)(weights.biases + uint64_t(2 * layer * Hidden));
    }

    static CoopVec<half, M> DenseInferencing<let M : int, let K : int>(CoopVecMlpWeights weights, int layer,
                                                                        CoopVec<half, K> input)
    {
        return coopVecMatMulAdd<half, M, K>(input, CoopVecComponentType.Float16, MatrixAddress(weights, layer),
                                            CoopVecComponentType.Float16, BiasAddress(weights, layer),
                                            CoopVecComponentType.Float16, CoopVecMatrixLayout.InferencingOptimal,
                                            false, 0);
    }

    static CoopVec<half, M> DenseTraining<let M : int, let K : int>(CoopVecMlpWeights weights, int layer,
                                                                     CoopVec<half, K> input)
    {
        return coopVecMatMulAdd<half, M, K>(input, CoopVecComponentType.Float16, MatrixAddress(weights, layer),
                                            CoopVecComponentType.Float16, BiasAddress(weights, layer),
                                            CoopVecComponentType.Float16, CoopVecMatrixLayout.TrainingOptimal,
                                            false, 0);
    }

    // W^T * dOutput for the layer whose matrix is M_out rows of K_in: returns K_in values.
    static CoopVec<half, K> Transposed<let K : int, let M : int>(CoopVecMlpWeights weights, int layer,
                                                                  CoopVec<half, M> dOutput)
    {
        return coopVecMatMul<half, K, M>(dOutput, CoopVecComponentType.Float16, MatrixAddress(weights, layer),
                                         CoopVecComponentType.Float16, CoopVecMatrixLayout.TrainingOptimal, true, 0);
    }

    // dW += dOutput * input^T into the fp32 TrainingOptimal matrix; db += dOutput into the flat array.
    static void Accumulate<let M : int, let K : int>(CoopVecMlpGradients gradients, int layer, int flatBiasIndex,
                                                     CoopVec<half, M> dOutput, CoopVec<half, K> input)
    {
        coopVecOuterProductAccumulate(dOutput, input,
                                      (void*)(gradients.matrices + gradients.matrixOffsets[layer]), 0,
                                      CoopVecMatrixLayout.TrainingOptimal, CoopVecComponentType.Float32);
        coopVecReduceSumAccumulate(CoopVec<float, M>(dOutput),
                                   (void*)(gradients.flat + uint64_t(4 * flatBiasIndex)));
    }

    static CoopVec<half, N> Relu<let N : int>(CoopVec<half, N> values)
    {
        return max(values, CoopVec<half, N>(half(0.0)));
    }

    // A ReLU passes the gradient where it passed the value; activation is the ReLU's output.
    static CoopVec<half, N> ReluBackward<let N : int>(CoopVec<half, N> activation, CoopVec<half, N> gradient)
    {
        var result = gradient;
        [ForceUnroll]
        for (int i = 0; i < N; ++i)
        {
            if (!(activation[i] > half(0.0)))
            {
                result[i] = half(0.0);
            }
        }
        return result;
    }
}
