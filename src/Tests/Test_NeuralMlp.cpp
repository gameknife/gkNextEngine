#include <catch2/catch_test_macros.hpp>

#include "TestCommon.hpp"

#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Vulkan/BufferUtil.hpp"
#include "Engine/Vulkan/CommandExecution.hpp"
#include "Engine/Vulkan/GpuResources.hpp"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <random>
#include <vector>

// The scalar backend of assets/shaders/common/NeuralMlp.slang, driven through
// Util.NeuralMlpTestScalar.comp.slang (docs/designs/neural-radiance-cache-design.md §11, tests 1 and 3).
namespace
{
    constexpr const char* neuralMlpScalarShader = "assets/shaders/Util.NeuralMlpTestScalar.comp.slang.spv";

    // The test network, ScalarMlp<32, 64, 3, 16>: the NRC shape.
    constexpr int neuralInputs = 32;
    constexpr int neuralHidden = 64;
    constexpr int neuralHiddenLayers = 3;
    constexpr int neuralOutputs = 16;
    constexpr int neuralParamCount = (neuralInputs * neuralHidden + neuralHidden) +
        (neuralHiddenLayers - 1) * (neuralHidden * neuralHidden + neuralHidden) +
        (neuralHidden * neuralOutputs + neuralOutputs);
    static_assert(neuralParamCount == 11472, "the design quotes about 11.5k parameters");

    constexpr uint32_t neuralThreadsPerGroup = 64;
    constexpr int neuralLossChannels = 3;
    // relativeL2Epsilon in NeuralMlp.slang.
    constexpr float neuralRelativeL2Epsilon = 1e-2f;

    enum class ENeuralTestMode : uint32_t
    {
        Evaluate = 0,
        TrainStep = 1,
        Adam = 2,
        LossGradient = 3,
    };

    // Mirrors PushConsts of Util.NeuralMlpTestScalar.comp.slang after the 16-byte view header.
    struct FNeuralMlpTestParams
    {
        ENeuralTestMode mode = ENeuralTestMode::Evaluate;
        uint32_t count = 0;
        uint32_t step = 0;
        uint32_t seed = 0;
        float learningRate = 0.0f;
        float beta1 = 0.0f;
        float beta2 = 0.0f;
        float epsilon = 0.0f;
        float gradientScale = 0.0f;
        uint32_t pad0 = 0;
        uint32_t pad1 = 0;
        uint32_t pad2 = 0;
        VkDeviceAddress paramsAddress = 0;
        VkDeviceAddress gradientsAddress = 0;
        VkDeviceAddress momentsAddress = 0;
        VkDeviceAddress inputAddress = 0;
        VkDeviceAddress outputAddress = 0;
    };
    static_assert(sizeof(FNeuralMlpTestParams) == 88, "push-constant layout must match the shader");

    // A device-local storage buffer with a device address, filled from and read back through staging.
    class FNeuralDeviceBuffer
    {
    public:
        FNeuralDeviceBuffer(Vulkan::CommandPool& commandPool, const char* name, const std::vector<float>& content)
        {
            Vulkan::BufferUtil::CreateDeviceBuffer(
                commandPool, name, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                content, buffer_, memory_);
            size_ = content.size();
        }

        ~FNeuralDeviceBuffer()
        {
            // The buffer owns the binding, so it must go before the memory backing it.
            buffer_.reset();
            memory_.reset();
        }

        VkDeviceAddress Address() const { return buffer_->GetDeviceAddress(); }
        VkBuffer Handle() const { return buffer_->Handle(); }

        std::vector<float> Read(Vulkan::CommandPool& commandPool) const
        {
            std::vector<float> content(size_);
            Vulkan::BufferUtil::CopyToStagingBuffer(commandPool, *buffer_, content);
            return content;
        }

    private:
        std::unique_ptr<Vulkan::Buffer> buffer_;
        std::unique_ptr<Vulkan::DeviceMemory> memory_;
        size_t size_ = 0;
    };

    uint32_t NeuralGroupCount(uint32_t threads)
    {
        return (threads + neuralThreadsPerGroup - 1) / neuralThreadsPerGroup;
    }

    // Every compute write before it is visible to every compute read and write after it.
    void NeuralComputeBarrier(VkCommandBuffer commandBuffer)
    {
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &barrier, 0, nullptr, 0, nullptr);
    }

    // He-uniform weights for the ReLU layers, zero biases, in the flat row-major layout of NeuralMlp.slang.
    std::vector<float> NeuralInitialParams(uint32_t seed)
    {
        std::mt19937 rng(seed);
        std::vector<float> params;
        params.reserve(neuralParamCount);
        const auto appendLayer = [&](int inputs, int outputs)
        {
            const float limit = std::sqrt(6.0f / static_cast<float>(inputs));
            std::uniform_real_distribution<float> weight(-limit, limit);
            for (int i = 0; i < inputs * outputs; ++i)
            {
                params.push_back(weight(rng));
            }
            params.insert(params.end(), outputs, 0.0f);
        };
        appendLayer(neuralInputs, neuralHidden);
        for (int layer = 1; layer < neuralHiddenLayers; ++layer)
        {
            appendLayer(neuralHidden, neuralHidden);
        }
        appendLayer(neuralHidden, neuralOutputs);
        return params;
    }

    float NeuralTarget(float x, float y)
    {
        constexpr float pi = 3.14159265358979f;
        return std::sin(pi * x) * std::cos(pi * y);
    }

    // Mean relative L2 of the first network output over points, the measure the network trains on.
    float NeuralHeldOutLoss(const std::vector<float>& points, const std::vector<float>& outputs)
    {
        const size_t count = points.size() / 2;
        double sum = 0.0;
        for (size_t i = 0; i < count; ++i)
        {
            const float prediction = outputs[i * neuralOutputs];
            const float error = prediction - NeuralTarget(points[2 * i], points[2 * i + 1]);
            sum += error * error / (prediction * prediction + neuralRelativeL2Epsilon);
        }
        return static_cast<float>(sum / static_cast<double>(count));
    }
}

TEST_CASE_METHOD(EngineTestFixture, "Scalar MLP learns sin(pi x) cos(pi y)", "[GPU][Unit][Neural]")
{
    auto& renderer = engine_->GetRenderer();
    if (!renderer.SupportsBufferFloat32AtomicAdd())
    {
        SKIP("the device has no fp32 buffer atomic add, which gradient accumulation needs");
    }
    auto& commandPool = renderer.CommandPool();

    // Design §6 starting point: Adam at lr 1e-2, beta1 0.9, beta2 0.99 (instant-ngp's epsilon).
    constexpr uint32_t steps = 1000;
    constexpr uint32_t batch = 4096;
    constexpr uint32_t stepsPerSubmit = 100;
    constexpr uint32_t heldOutCount = 1024;

    std::vector<float> heldOutPoints;
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> coordinate(-1.0f, 1.0f);
        for (uint32_t i = 0; i < 2 * heldOutCount; ++i)
        {
            heldOutPoints.push_back(coordinate(rng));
        }
    }

    FNeuralDeviceBuffer params(commandPool, "NeuralMlpTest Params", NeuralInitialParams(1234));
    FNeuralDeviceBuffer gradients(commandPool, "NeuralMlpTest Gradients", std::vector<float>(neuralParamCount, 0.0f));
    FNeuralDeviceBuffer moments(commandPool, "NeuralMlpTest Moments", std::vector<float>(2 * neuralParamCount, 0.0f));
    FNeuralDeviceBuffer lossCurve(commandPool, "NeuralMlpTest Loss", std::vector<float>(steps + 1, 0.0f));
    FNeuralDeviceBuffer points(commandPool, "NeuralMlpTest Points", heldOutPoints);
    FNeuralDeviceBuffer outputs(commandPool, "NeuralMlpTest Outputs",
                                std::vector<float>(heldOutCount * neuralOutputs, 0.0f));

    Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline pipeline(
        renderer.SwapChain(), neuralMlpScalarShader, sizeof(FNeuralMlpTestParams));

    FNeuralMlpTestParams base;
    base.seed = 0x9e3779b9u;
    base.learningRate = 1e-2f;
    base.beta1 = 0.9f;
    base.beta2 = 0.99f;
    base.epsilon = 1e-15f;
    base.gradientScale = 1.0f / static_cast<float>(batch);
    base.paramsAddress = params.Address();
    base.gradientsAddress = gradients.Address();
    base.momentsAddress = moments.Address();

    const auto evaluateHeldOut = [&]
    {
        FNeuralMlpTestParams evaluate = base;
        evaluate.mode = ENeuralTestMode::Evaluate;
        evaluate.count = heldOutCount;
        evaluate.inputAddress = points.Address();
        evaluate.outputAddress = outputs.Address();
        Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
        {
            pipeline.BindPipeline(commandBuffer, &evaluate);
            vkCmdDispatch(commandBuffer, NeuralGroupCount(heldOutCount), 1, 1);
        });
        return NeuralHeldOutLoss(heldOutPoints, outputs.Read(commandPool));
    };

    const float initialLoss = evaluateHeldOut();

    const auto start = std::chrono::steady_clock::now();
    for (uint32_t first = 1; first <= steps; first += stepsPerSubmit)
    {
        const uint32_t last = std::min(steps, first + stepsPerSubmit - 1);
        Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
        {
            for (uint32_t step = first; step <= last; ++step)
            {
                FNeuralMlpTestParams train = base;
                train.mode = ENeuralTestMode::TrainStep;
                train.count = batch;
                train.step = step;
                train.outputAddress = lossCurve.Address();
                pipeline.BindPipeline(commandBuffer, &train);
                vkCmdDispatch(commandBuffer, NeuralGroupCount(batch), 1, 1);
                NeuralComputeBarrier(commandBuffer);

                FNeuralMlpTestParams adam = base;
                adam.mode = ENeuralTestMode::Adam;
                adam.count = neuralParamCount;
                adam.step = step;
                pipeline.BindPipeline(commandBuffer, &adam);
                vkCmdDispatch(commandBuffer, NeuralGroupCount(neuralParamCount), 1, 1);
                NeuralComputeBarrier(commandBuffer);
            }
        });
    }
    const double trainSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    const float finalLoss = evaluateHeldOut();
    const std::vector<float> curve = lossCurve.Read(commandPool);
    const auto meanLoss = [&](uint32_t step) { return curve[step] / static_cast<float>(batch); };

    INFO("held-out relative L2: " << initialLoss << " before, " << finalLoss << " after " << steps << " steps ("
         << trainSeconds << " s)");
    INFO("training loss at steps 1 / 10 / 100 / 500 / 1000: " << meanLoss(1) << " / " << meanLoss(10) << " / "
         << meanLoss(100) << " / " << meanLoss(500) << " / " << meanLoss(1000));
    CHECK(std::isfinite(finalLoss));
    CHECK(finalLoss < 1e-2f);
}

TEST_CASE_METHOD(EngineTestFixture, "Relative L2 loss gradient matches central differences", "[GPU][Unit][Neural]")
{
    auto& renderer = engine_->GetRenderer();
    if (!renderer.SupportsBufferFloat32AtomicAdd())
    {
        SKIP("the device has no fp32 buffer atomic add, which the test shader declares");
    }
    auto& commandPool = renderer.CommandPool();

    constexpr uint32_t pointCount = 64;
    std::vector<float> input;
    {
        std::mt19937 rng(11);
        std::uniform_real_distribution<float> value(-2.0f, 2.0f);
        for (uint32_t i = 0; i < pointCount * 2 * neuralLossChannels; ++i)
        {
            input.push_back(value(rng));
        }
    }

    FNeuralDeviceBuffer inputBuffer(commandPool, "NeuralMlpTest LossInput", input);
    FNeuralDeviceBuffer outputBuffer(commandPool, "NeuralMlpTest LossOutput",
                                     std::vector<float>(pointCount * 4 * neuralLossChannels, 0.0f));

    Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline pipeline(
        renderer.SwapChain(), neuralMlpScalarShader, sizeof(FNeuralMlpTestParams));

    FNeuralMlpTestParams params;
    params.mode = ENeuralTestMode::LossGradient;
    params.count = pointCount;
    params.inputAddress = inputBuffer.Address();
    params.outputAddress = outputBuffer.Address();
    Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
    {
        pipeline.BindPipeline(commandBuffer, &params);
        vkCmdDispatch(commandBuffer, NeuralGroupCount(pointCount), 1, 1);
    });
    const std::vector<float> output = outputBuffer.Read(commandPool);

    for (uint32_t point = 0; point < pointCount; ++point)
    {
        const float* row = &output[point * 4 * neuralLossChannels];
        for (int c = 0; c < neuralLossChannels; ++c)
        {
            const float gradient = row[c];
            const float lossPlus = row[neuralLossChannels + c];
            const float lossMinus = row[2 * neuralLossChannels + c];
            const float h = row[3 * neuralLossChannels + c];
            const float difference = (lossPlus - lossMinus) / (2.0f * h);
            // Relative error 1e-3, on top of what fp32 rounding of the two loss values can contribute
            // (the other channels' terms ride along in both and do not cancel exactly).
            const float rounding = 8.0f * FLT_EPSILON * std::max(std::abs(lossPlus), std::abs(lossMinus)) / (2.0f * h);
            const float tolerance = 1e-3f * std::max(std::abs(gradient), std::abs(difference)) + rounding;
            INFO("point " << point << " channel " << c << ": prediction "
                 << input[point * 2 * neuralLossChannels + c] << ", target "
                 << input[point * 2 * neuralLossChannels + neuralLossChannels + c] << ", autodiff " << gradient
                 << ", central difference " << difference);
            CHECK(std::abs(gradient - difference) <= tolerance);
        }
    }
}
