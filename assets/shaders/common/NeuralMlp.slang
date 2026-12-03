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
