#include <catch2/catch_test_macros.hpp>

#include "TestCommon.hpp"

#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Vulkan/BufferUtil.hpp"
#include "Engine/Vulkan/CommandExecution.hpp"
#include "Engine/Vulkan/CooperativeVector.hpp"
#include "Engine/Vulkan/GpuResources.hpp"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <random>
#include <vector>

// The neural MLP of assets/shaders/common/NeuralMlp.slang, both backends, and the hash-grid encoding of
// common/NeuralHashGrid.slang, driven through
// Util.NeuralMlpTestScalar / Util.NeuralMlpTest.comp.slang (docs/designs/neural-radiance-cache-design.md §11).
// The task and the shader modes are described in assets/shaders/common/NeuralMlpTest.slang.
namespace
{
    constexpr const char* neuralMlpScalarShader = "assets/shaders/Util.NeuralMlpTestScalar.comp.slang.spv";
    constexpr const char* neuralMlpCoopVecShader = "assets/shaders/Util.NeuralMlpTest.comp.slang.spv";

    // The test network, 32 -> 64 -> 64 -> 64 -> 16: the NRC shape.
    constexpr int neuralInputs = 32;
    constexpr int neuralHidden = 64;
    constexpr int neuralHiddenLayers = 3;
    constexpr int neuralOutputs = 16;
    constexpr int neuralParamCount = (neuralInputs * neuralHidden + neuralHidden) +
        (neuralHiddenLayers - 1) * (neuralHidden * neuralHidden + neuralHidden) +
        (neuralHidden * neuralOutputs + neuralOutputs);
    static_assert(neuralParamCount == 11472, "the design quotes about 11.5k parameters");
    // CoopVecMlp.BiasCount.
    constexpr int neuralBiasCount = neuralHiddenLayers * neuralHidden + neuralOutputs;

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
        PackBias = 4,
        HashGridEncode = 5,
        HashGridBackward = 6,
    };

    // The NRC hash grid (design §6): 10 levels of 2 features, 2^16 entries a level, cells from 16 m down
    // to 0.1 m. A point's row in the hash-grid modes is its position, a pad and its feature gradient.
    constexpr int neuralHashLevels = 10;
    constexpr int neuralHashFeatures = 2 * neuralHashLevels;
    constexpr int neuralHashRowFloats = 4 + neuralHashFeatures;
    constexpr uint32_t neuralHashTableSize = 1u << 16;
    constexpr float neuralHashCoarsestCell = 16.0f;
    constexpr float neuralHashFinestCell = 0.1f;

    // Mirrors PushConsts of common/NeuralMlpTest.slang after the 16-byte view header.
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
        uint32_t hashTableMask = 0;
        float hashCoarsestScale = 0.0f;
        float hashLevelGrowth = 0.0f;
        VkDeviceAddress paramsAddress = 0;
        VkDeviceAddress gradientsAddress = 0;
        VkDeviceAddress momentsAddress = 0;
        VkDeviceAddress inputAddress = 0;
        VkDeviceAddress outputAddress = 0;
        VkDeviceAddress tableAddress = 0;
    };
    static_assert(sizeof(FNeuralMlpTestParams) == 96, "push-constant layout must match the shader");

    // Mirror CoopVecMlpWeights / CoopVecMlpGradients (NeuralMlp.slang, coopVecMlpMaxLayers = 8) and the
    // NetworkTable of Util.NeuralMlpTest.comp.slang.
    constexpr int neuralMaxLayers = 8;
    struct FNeuralCoopVecWeights
    {
        VkDeviceAddress matrices = 0;
        VkDeviceAddress biases = 0;
        uint32_t matrixOffsets[neuralMaxLayers] = {};
    };
    static_assert(sizeof(FNeuralCoopVecWeights) == 48, "layout must match CoopVecMlpWeights");

    struct FNeuralCoopVecGradients
    {
        VkDeviceAddress matrices = 0;
        VkDeviceAddress flat = 0;
        uint32_t matrixOffsets[neuralMaxLayers] = {};
    };
    static_assert(sizeof(FNeuralCoopVecGradients) == 48, "layout must match CoopVecMlpGradients");

    struct FNeuralNetworkTable
    {
        FNeuralCoopVecWeights inference;
        FNeuralCoopVecWeights training;
        FNeuralCoopVecGradients gradients;
    };
    static_assert(sizeof(FNeuralNetworkTable) == 144, "layout must match NetworkTable");

    // A device-local storage buffer with a 64-byte aligned device address (what cooperative-vector matrix
    // conversion requires of both ends), filled from and read back through staging.
    class FNeuralDeviceBuffer
    {
    public:
        template <class T>
        FNeuralDeviceBuffer(Vulkan::CommandPool& commandPool, const char* name, const std::vector<T>& content)
        {
            const auto& device = commandPool.Device();
            bytes_ = content.size() * sizeof(T);
            buffer_ = std::make_unique<Vulkan::Buffer>(
                device, bytes_,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            memory_ = std::make_unique<Vulkan::DeviceMemory>(buffer_->AllocateMemory(
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                {.AllocateFlags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, .MinAlignment = 64}));
            device.DebugUtils().SetObjectName(buffer_->Handle(), name);
            Vulkan::BufferUtil::CopyFromStagingBuffer(commandPool, *buffer_, content);
        }

        // Zero-filled.
        FNeuralDeviceBuffer(Vulkan::CommandPool& commandPool, const char* name, VkDeviceSize bytes) :
            FNeuralDeviceBuffer(commandPool, name, std::vector<uint8_t>(static_cast<size_t>(bytes), 0))
        {
        }

        ~FNeuralDeviceBuffer()
        {
            // The buffer owns the binding, so it must go before the memory backing it.
            buffer_.reset();
            memory_.reset();
        }

        VkDeviceAddress Address() const { return buffer_->GetDeviceAddress(); }
        VkBuffer Handle() const { return buffer_->Handle(); }

        template <class T>
        std::vector<T> Read(Vulkan::CommandPool& commandPool) const
        {
            std::vector<T> content(bytes_ / sizeof(T));
            Vulkan::BufferUtil::CopyToStagingBuffer(commandPool, *buffer_, content);
            return content;
        }

    private:
        std::unique_ptr<Vulkan::Buffer> buffer_;
        std::unique_ptr<Vulkan::DeviceMemory> memory_;
        size_t bytes_ = 0;
    };

    uint32_t NeuralGroupCount(uint32_t threads)
    {
        return (threads + neuralThreadsPerGroup - 1) / neuralThreadsPerGroup;
    }

    // Every compute, transfer or matrix-conversion write before it is visible to every such access after
    // it. vkCmdConvertCooperativeVectorMatrixNV runs in a synchronization2-only stage, which a
    // synchronization1 barrier reaches through ALL_COMMANDS.
    void NeuralBarrier(VkCommandBuffer commandBuffer)
    {
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT |
            VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             0, 1, &barrier, 0, nullptr, 0, nullptr);
    }

    void NeuralDispatch(VkCommandBuffer commandBuffer, Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline& pipeline,
                        const FNeuralMlpTestParams& params)
    {
        pipeline.BindPipeline(commandBuffer, &params);
        vkCmdDispatch(commandBuffer, NeuralGroupCount(params.count), 1, 1);
        NeuralBarrier(commandBuffer);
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

    std::vector<float> NeuralHeldOutPoints(uint32_t count)
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> coordinate(-1.0f, 1.0f);
        std::vector<float> points;
        for (uint32_t i = 0; i < 2 * count; ++i)
        {
            points.push_back(coordinate(rng));
        }
        return points;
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

    // The fit both backends run (design §6 starting point: Adam at lr 1e-2, beta1 0.9, beta2 0.99 with
    // instant-ngp's epsilon), over the flat parameters, gradients and moments.
    struct FNeuralFit
    {
        static constexpr uint32_t steps = 1000;
        static constexpr uint32_t batch = 4096;
        static constexpr uint32_t stepsPerSubmit = 100;
        static constexpr uint32_t heldOutCount = 1024;

        std::vector<float> heldOutPoints = NeuralHeldOutPoints(heldOutCount);
        FNeuralDeviceBuffer params;
        FNeuralDeviceBuffer gradients;
        FNeuralDeviceBuffer moments;
        FNeuralDeviceBuffer lossCurve;
        FNeuralDeviceBuffer points;
        FNeuralDeviceBuffer outputs;

        explicit FNeuralFit(Vulkan::CommandPool& commandPool) :
            params(commandPool, "NeuralMlpTest Params", NeuralInitialParams(1234)),
            gradients(commandPool, "NeuralMlpTest Gradients", std::vector<float>(neuralParamCount, 0.0f)),
            moments(commandPool, "NeuralMlpTest Moments", std::vector<float>(2 * neuralParamCount, 0.0f)),
            lossCurve(commandPool, "NeuralMlpTest Loss", std::vector<float>(steps + 1, 0.0f)),
            points(commandPool, "NeuralMlpTest Points", heldOutPoints),
            outputs(commandPool, "NeuralMlpTest Outputs", std::vector<float>(heldOutCount * neuralOutputs, 0.0f))
        {
        }

        FNeuralMlpTestParams Base(VkDeviceAddress tableAddress) const
        {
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
            base.tableAddress = tableAddress;
            return base;
        }

        FNeuralMlpTestParams Evaluate(VkDeviceAddress tableAddress) const
        {
            FNeuralMlpTestParams evaluate = Base(tableAddress);
            evaluate.mode = ENeuralTestMode::Evaluate;
            evaluate.count = heldOutCount;
            evaluate.inputAddress = points.Address();
            evaluate.outputAddress = outputs.Address();
            return evaluate;
        }

        FNeuralMlpTestParams Train(VkDeviceAddress tableAddress, uint32_t step) const
        {
            FNeuralMlpTestParams train = Base(tableAddress);
            train.mode = ENeuralTestMode::TrainStep;
            train.count = batch;
            train.step = step;
            train.outputAddress = lossCurve.Address();
            return train;
        }

        FNeuralMlpTestParams Adam(VkDeviceAddress tableAddress, uint32_t step) const
        {
            FNeuralMlpTestParams adam = Base(tableAddress);
            adam.mode = ENeuralTestMode::Adam;
            adam.count = neuralParamCount;
            adam.step = step;
            return adam;
        }

        // Records steps first .. last through recordStep, stepsPerSubmit to a submission; returns seconds.
        double Run(Vulkan::CommandPool& commandPool, const std::function<void(VkCommandBuffer, uint32_t)>& recordStep)
        {
            const auto start = std::chrono::steady_clock::now();
            for (uint32_t first = 1; first <= steps; first += stepsPerSubmit)
            {
                const uint32_t last = std::min(steps, first + stepsPerSubmit - 1);
                Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
                {
                    for (uint32_t step = first; step <= last; ++step)
                    {
                        recordStep(commandBuffer, step);
                    }
                });
            }
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        }

        float HeldOutLoss(Vulkan::CommandPool& commandPool) const
        {
            return NeuralHeldOutLoss(heldOutPoints, outputs.Read<float>(commandPool));
        }

        float MeanLoss(Vulkan::CommandPool& commandPool, uint32_t step) const
        {
            return lossCurve.Read<float>(commandPool)[step] / static_cast<float>(batch);
        }
    };

    // The cooperative-vector copies of a network whose authoritative parameters are a flat fp32 array:
    // fp16 InferencingOptimal and TrainingOptimal matrices, packed fp16 biases, fp32 TrainingOptimal weight
    // gradients, and the table Util.NeuralMlpTest.comp.slang reads their addresses from.
    class FNeuralCoopVecNetwork
    {
    public:
        FNeuralCoopVecNetwork(Vulkan::VulkanBaseRenderer& renderer, const FNeuralDeviceBuffer& params,
                              const FNeuralDeviceBuffer& gradients) :
            params_(params),
            gradients_(gradients),
            inferencePack_(Pack(renderer, Vulkan::ECooperativeVectorComponent::Float16,
                                Vulkan::ECooperativeVectorLayout::InferencingOptimal)),
            trainingPack_(Pack(renderer, Vulkan::ECooperativeVectorComponent::Float16,
                               Vulkan::ECooperativeVectorLayout::TrainingOptimal)),
            gradientPack_(Pack(renderer, Vulkan::ECooperativeVectorComponent::Float32,
                               Vulkan::ECooperativeVectorLayout::TrainingOptimal)),
            inferenceMatrices_(renderer.CommandPool(), "NeuralMlpTest InferenceMatrices", inferencePack_.Size()),
            trainingMatrices_(renderer.CommandPool(), "NeuralMlpTest TrainingMatrices", trainingPack_.Size()),
            gradientMatrices_(renderer.CommandPool(), "NeuralMlpTest GradientMatrices", gradientPack_.Size()),
            biases_(renderer.CommandPool(), "NeuralMlpTest Biases", VkDeviceSize(neuralBiasCount * 2))
        {
            FNeuralNetworkTable table;
            table.inference.matrices = inferenceMatrices_.Address();
            table.inference.biases = biases_.Address();
            table.training.matrices = trainingMatrices_.Address();
            table.training.biases = biases_.Address();
            table.gradients.matrices = gradientMatrices_.Address();
            table.gradients.flat = gradients_.Address();
            for (size_t layer = 0; layer < inferencePack_.Offsets().size(); ++layer)
            {
                table.inference.matrixOffsets[layer] = inferencePack_.Offsets()[layer];
                table.training.matrixOffsets[layer] = trainingPack_.Offsets()[layer];
                table.gradients.matrixOffsets[layer] = gradientPack_.Offsets()[layer];
            }
            table_ = std::make_unique<FNeuralDeviceBuffer>(renderer.CommandPool(), "NeuralMlpTest Table",
                                                           std::vector<FNeuralNetworkTable>{table});
        }

        VkDeviceAddress TableAddress() const { return table_->Address(); }

        // Flat fp32 parameters -> the fp16 matrices of one layout, and the fp16 biases both layouts share.
        void RecordWeights(VkCommandBuffer commandBuffer,
                           Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline& pipeline, bool inference) const
        {
            if (inference)
            {
                inferencePack_.RecordFromRowMajor(commandBuffer, params_.Address(), inferenceMatrices_.Address());
            }
            else
            {
                trainingPack_.RecordFromRowMajor(commandBuffer, params_.Address(), trainingMatrices_.Address());
            }
            FNeuralMlpTestParams pack;
            pack.mode = ENeuralTestMode::PackBias;
            pack.count = neuralBiasCount;
            pack.paramsAddress = params_.Address();
            pack.tableAddress = TableAddress();
            NeuralDispatch(commandBuffer, pipeline, pack);
        }

        // The accumulated weight gradients -> their slots of the flat fp32 gradients, then a clean slate for
        // the next step. The bias gradients were accumulated in the flat array directly.
        void RecordGradients(VkCommandBuffer commandBuffer) const
        {
            gradientPack_.RecordToRowMajor(commandBuffer, gradientMatrices_.Address(), gradients_.Address());
            NeuralBarrier(commandBuffer);
            vkCmdFillBuffer(commandBuffer, gradientMatrices_.Handle(), 0, VK_WHOLE_SIZE, 0);
            NeuralBarrier(commandBuffer);
        }

    private:
        static Vulkan::CooperativeVectorMatrixPack Pack(Vulkan::VulkanBaseRenderer& renderer,
                                                        Vulkan::ECooperativeVectorComponent component,
                                                        Vulkan::ECooperativeVectorLayout layout)
        {
            return Vulkan::CooperativeVectorMatrixPack(
                renderer.Device().Handle(), renderer.CooperativeVectorFunctions(),
                Vulkan::NeuralMlpMatrices(neuralInputs, neuralHidden, neuralHiddenLayers, neuralOutputs), component,
                layout);
        }

        const FNeuralDeviceBuffer& params_;
        const FNeuralDeviceBuffer& gradients_;
        Vulkan::CooperativeVectorMatrixPack inferencePack_;
        Vulkan::CooperativeVectorMatrixPack trainingPack_;
        Vulkan::CooperativeVectorMatrixPack gradientPack_;
        FNeuralDeviceBuffer inferenceMatrices_;
        FNeuralDeviceBuffer trainingMatrices_;
        FNeuralDeviceBuffer gradientMatrices_;
        FNeuralDeviceBuffer biases_;
        std::unique_ptr<FNeuralDeviceBuffer> table_;
    };

    // CPU mirror of HashGridEncoding<10> (assets/shaders/common/NeuralHashGrid.slang). Level l has
    // coarsestScale * levelGrowth^l cells per metre, built by repeated fp32 multiplication as the shader
    // does, so both sides scale a point to the same floats and pick the same cells.
    struct FNeuralHashGrid
    {
        float coarsestScale = 1.0f / neuralHashCoarsestCell;
        float levelGrowth = static_cast<float>(
            std::pow(static_cast<double>(neuralHashCoarsestCell / neuralHashFinestCell), 1.0 / (neuralHashLevels - 1)));

        // visit(level, entry, weight) for the 8 corners of the point's cell at every level; entry indexes the
        // table in two-feature entries, and a feature is the weighted sum of its entries.
        template <class Visit>
        void Corners(const float* position, Visit&& visit) const
        {
            float scale = coarsestScale;
            for (int level = 0; level < neuralHashLevels; ++level)
            {
                int32_t cell[3];
                float t[3];
                for (int axis = 0; axis < 3; ++axis)
                {
                    const float scaled = position[axis] * scale;
                    const float cellFloor = std::floor(scaled);
                    t[axis] = scaled - cellFloor;
                    cell[axis] = static_cast<int32_t>(cellFloor);
                }
                for (int corner = 0; corner < 8; ++corner)
                {
                    const int offset[3] = {corner & 1, (corner >> 1) & 1, corner >> 2};
                    float weight = 1.0f;
                    uint32_t c[3];
                    for (int axis = 0; axis < 3; ++axis)
                    {
                        weight *= offset[axis] != 0 ? t[axis] : 1.0f - t[axis];
                        c[axis] = static_cast<uint32_t>(cell[axis] + offset[axis]);
                    }
                    const uint32_t hash = c[0] ^ (c[1] * 2654435761u) ^ (c[2] * 805459861u);
                    visit(level, static_cast<size_t>(level) * neuralHashTableSize + (hash & (neuralHashTableSize - 1)),
                          weight);
                }
                scale *= levelGrowth;
            }
        }

        // The smallest distance from the point to a cell face, in cells, over every level and axis.
        float FaceDistance(const float* position) const
        {
            float distance = 1.0f;
            float scale = coarsestScale;
            for (int level = 0; level < neuralHashLevels; ++level)
            {
                for (int axis = 0; axis < 3; ++axis)
                {
                    const float scaled = position[axis] * scale;
                    const float t = scaled - std::floor(scaled);
                    distance = std::min({distance, t, 1.0f - t});
                }
                scale *= levelGrowth;
            }
            return distance;
        }
    };

    // A normal fp16 value, as its bits, to float; exact.
    float NeuralHalfToFloat(uint16_t bits)
    {
        const uint32_t sign = static_cast<uint32_t>(bits & 0x8000u) << 16;
        const uint32_t exponent = (bits >> 10) & 0x1fu;
        const uint32_t mantissa = bits & 0x3ffu;
        const uint32_t floatBits = sign | ((exponent + 112u) << 23) | (mantissa << 13);
        float value = 0.0f;
        std::memcpy(&value, &floatBits, sizeof(value));
        return value;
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
    Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline pipeline(
        renderer.SwapChain(), neuralMlpScalarShader, sizeof(FNeuralMlpTestParams));

    FNeuralFit fit(commandPool);
    const auto evaluateHeldOut = [&]
    {
        Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
        {
            NeuralDispatch(commandBuffer, pipeline, fit.Evaluate(0));
        });
        return fit.HeldOutLoss(commandPool);
    };

    const float initialLoss = evaluateHeldOut();
    const double trainSeconds = fit.Run(commandPool, [&](VkCommandBuffer commandBuffer, uint32_t step)
    {
        NeuralDispatch(commandBuffer, pipeline, fit.Train(0, step));
        NeuralDispatch(commandBuffer, pipeline, fit.Adam(0, step));
    });
    const float finalLoss = evaluateHeldOut();

    // Measured on an RTX 4070: 2e-4 .. 2.8e-3 over 26 runs (the atomic order varies and the last steps at
    // lr 1e-2 still jump), so 1e-2 leaves a margin of 3.5x over the worst.
    INFO("held-out relative L2: " << initialLoss << " before, " << finalLoss << " after " << FNeuralFit::steps
         << " steps (" << trainSeconds << " s)");
    INFO("training loss at steps 1 / 100 / 1000: " << fit.MeanLoss(commandPool, 1) << " / "
         << fit.MeanLoss(commandPool, 100) << " / " << fit.MeanLoss(commandPool, 1000));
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
        NeuralDispatch(commandBuffer, pipeline, params);
    });
    const std::vector<float> output = outputBuffer.Read<float>(commandPool);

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

// The hash-grid features and the table gradient bwd_diff produces, against the CPU mirror entry by entry,
// and the gradient against a central difference of the GPU encoding along a random table direction.
TEST_CASE_METHOD(EngineTestFixture, "Hash-grid encoding and its autodiff gradient match a reference",
                 "[GPU][Unit][Neural]")
{
    auto& renderer = engine_->GetRenderer();
    if (!renderer.SupportsBufferFloat32AtomicAdd())
    {
        SKIP("the device has no fp32 buffer atomic add, which gradient accumulation needs");
    }
    auto& commandPool = renderer.CommandPool();

    constexpr uint32_t pointCount = 64;
    const size_t tableFloats = static_cast<size_t>(neuralHashLevels) * neuralHashTableSize * 2;
    const FNeuralHashGrid grid;

    std::mt19937 rng(13);
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    std::vector<float> table(tableFloats);
    std::vector<float> direction(tableFloats);
    for (size_t i = 0; i < tableFloats; ++i)
    {
        table[i] = unit(rng);
        direction[i] = unit(rng);
    }
    // The encoding is linear in the table, so a central difference is exact for any step; a whole unit
    // keeps fp32 rounding of the two sides out of it.
    constexpr float step = 1.0f;
    std::vector<float> tablePlus(tableFloats);
    std::vector<float> tableMinus(tableFloats);
    for (size_t i = 0; i < tableFloats; ++i)
    {
        tablePlus[i] = table[i] + step * direction[i];
        tableMinus[i] = table[i] - step * direction[i];
    }

    // Points in a 100 m box around the origin, both signs of every coordinate. CPU and GPU round the same
    // products, but a point within rounding of a cell face could still fall into different cells.
    std::vector<float> rows;
    {
        std::uniform_real_distribution<float> coordinate(-50.0f, 50.0f);
        while (rows.size() < static_cast<size_t>(pointCount) * neuralHashRowFloats)
        {
            const float position[3] = {coordinate(rng), coordinate(rng), coordinate(rng)};
            if (grid.FaceDistance(position) < 1e-3f)
            {
                continue;
            }
            rows.insert(rows.end(), {position[0], position[1], position[2], 0.0f});
            for (int k = 0; k < neuralHashFeatures; ++k)
            {
                rows.push_back(unit(rng));
            }
        }
    }

    FNeuralDeviceBuffer tableBuffer(commandPool, "NeuralHashGridTest Table", table);
    FNeuralDeviceBuffer tablePlusBuffer(commandPool, "NeuralHashGridTest TablePlus", tablePlus);
    FNeuralDeviceBuffer tableMinusBuffer(commandPool, "NeuralHashGridTest TableMinus", tableMinus);
    FNeuralDeviceBuffer gradientBuffer(commandPool, "NeuralHashGridTest Gradients", std::vector<float>(tableFloats, 0.0f));
    FNeuralDeviceBuffer rowBuffer(commandPool, "NeuralHashGridTest Rows", rows);
    // The features of the three tables, one after the other.
    const size_t featureFloats = static_cast<size_t>(pointCount) * neuralHashFeatures;
    FNeuralDeviceBuffer featureBuffer(commandPool, "NeuralHashGridTest Features", std::vector<float>(3 * featureFloats, 0.0f));

    Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline pipeline(
        renderer.SwapChain(), neuralMlpScalarShader, sizeof(FNeuralMlpTestParams));

    FNeuralMlpTestParams base;
    base.count = pointCount;
    base.hashTableMask = neuralHashTableSize - 1;
    base.hashCoarsestScale = grid.coarsestScale;
    base.hashLevelGrowth = grid.levelGrowth;
    base.gradientsAddress = gradientBuffer.Address();
    base.inputAddress = rowBuffer.Address();
    Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
    {
        const VkDeviceAddress tables[3] = {tableBuffer.Address(), tablePlusBuffer.Address(), tableMinusBuffer.Address()};
        for (int run = 0; run < 3; ++run)
        {
            FNeuralMlpTestParams encode = base;
            encode.mode = ENeuralTestMode::HashGridEncode;
            encode.paramsAddress = tables[run];
            encode.outputAddress = featureBuffer.Address() + run * featureFloats * sizeof(float);
            NeuralDispatch(commandBuffer, pipeline, encode);
        }
        FNeuralMlpTestParams backward = base;
        backward.mode = ENeuralTestMode::HashGridBackward;
        backward.paramsAddress = tableBuffer.Address();
        NeuralDispatch(commandBuffer, pipeline, backward);
    });
    const std::vector<float> features = featureBuffer.Read<float>(commandPool);
    const std::vector<float> gradients = gradientBuffer.Read<float>(commandPool);

    std::vector<double> expectedFeatures(featureFloats, 0.0);
    std::vector<double> expectedGradients(tableFloats, 0.0);
    std::vector<uint8_t> touched(tableFloats, 0);
    for (uint32_t point = 0; point < pointCount; ++point)
    {
        const float* row = &rows[static_cast<size_t>(point) * neuralHashRowFloats];
        grid.Corners(row, [&](int level, size_t entry, float weight)
        {
            for (int feature = 0; feature < 2; ++feature)
            {
                const size_t index = 2 * entry + feature;
                const int k = 2 * level + feature;
                expectedFeatures[static_cast<size_t>(point) * neuralHashFeatures + k] += weight * table[index];
                expectedGradients[index] += weight * row[4 + k];
                touched[index] = 1;
            }
        });
    }

    // Features are sums of 8 products of values in [-1, 1]: rounding stays far below 1e-5.
    double worstFeature = 0.0;
    size_t worstFeatureIndex = 0;
    for (size_t i = 0; i < featureFloats; ++i)
    {
        const double error = std::abs(features[i] - expectedFeatures[i]);
        if (error > worstFeature)
        {
            worstFeature = error;
            worstFeatureIndex = i;
        }
    }
    INFO("worst feature: point " << worstFeatureIndex / neuralHashFeatures << " feature "
         << worstFeatureIndex % neuralHashFeatures << ", GPU " << features[worstFeatureIndex] << ", reference "
         << expectedFeatures[worstFeatureIndex]);
    CHECK(worstFeature <= 1e-5);

    // Every touched entry holds its sum of weighted feature gradients (atomics in any order), every other
    // entry stays exactly zero.
    size_t touchedCount = 0;
    size_t strayCount = 0;
    double worstGradient = 0.0;
    size_t worstGradientIndex = 0;
    for (size_t i = 0; i < tableFloats; ++i)
    {
        if (touched[i] == 0)
        {
            strayCount += gradients[i] != 0.0f ? 1 : 0;
            continue;
        }
        ++touchedCount;
        const double error = std::abs(gradients[i] - expectedGradients[i]) / std::max(1.0, std::abs(expectedGradients[i]));
        if (error > worstGradient)
        {
            worstGradient = error;
            worstGradientIndex = i;
        }
    }
    INFO("touched table floats: " << touchedCount << " of at most " << pointCount * neuralHashFeatures * 8);
    INFO("worst gradient: entry " << worstGradientIndex / 2 << " feature " << worstGradientIndex % 2 << ", GPU "
         << gradients[worstGradientIndex] << ", reference " << expectedGradients[worstGradientIndex]);
    CHECK(touchedCount > static_cast<size_t>(pointCount) * neuralHashFeatures * 4);
    CHECK(strayCount == 0);
    CHECK(worstGradient <= 1e-5);

    // d/ds of sum_points dFeatures . features(table + s * direction) at s = 0, by central difference of the
    // GPU encoding, against the directional derivative of the bwd_diff gradient.
    double objectivePlus = 0.0;
    double objectiveMinus = 0.0;
    for (uint32_t point = 0; point < pointCount; ++point)
    {
        for (int k = 0; k < neuralHashFeatures; ++k)
        {
            const double dFeature = rows[static_cast<size_t>(point) * neuralHashRowFloats + 4 + k];
            const size_t i = static_cast<size_t>(point) * neuralHashFeatures + k;
            objectivePlus += dFeature * features[featureFloats + i];
            objectiveMinus += dFeature * features[2 * featureFloats + i];
        }
    }
    const double difference = (objectivePlus - objectiveMinus) / (2.0 * step);
    double directional = 0.0;
    for (size_t i = 0; i < tableFloats; ++i)
    {
        directional += static_cast<double>(gradients[i]) * direction[i];
    }
    INFO("central difference " << difference << ", autodiff along the direction " << directional);
    CHECK(std::abs(difference - directional) <= 1e-3 * std::abs(directional));
}

TEST_CASE_METHOD(EngineTestFixture, "Cooperative-vector MLP learns sin(pi x) cos(pi y)", "[GPU][Unit][Neural]")
{
    auto& renderer = engine_->GetRenderer();
    if (!renderer.SupportsNeuralShading())
    {
        SKIP("cooperative vectors are off: " << renderer.CooperativeVector().unsupportedReason);
    }
    auto& commandPool = renderer.CommandPool();
    Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline pipeline(
        renderer.SwapChain(), neuralMlpCoopVecShader, sizeof(FNeuralMlpTestParams));

    FNeuralFit fit(commandPool);
    FNeuralCoopVecNetwork network(renderer, fit.params, fit.gradients);
    const VkDeviceAddress table = network.TableAddress();
    const auto evaluateHeldOut = [&]
    {
        Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
        {
            network.RecordWeights(commandBuffer, pipeline, true);
            NeuralDispatch(commandBuffer, pipeline, fit.Evaluate(table));
        });
        return fit.HeldOutLoss(commandPool);
    };

    const float initialLoss = evaluateHeldOut();
    Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
    {
        network.RecordWeights(commandBuffer, pipeline, false);
    });
    const double trainSeconds = fit.Run(commandPool, [&](VkCommandBuffer commandBuffer, uint32_t step)
    {
        NeuralDispatch(commandBuffer, pipeline, fit.Train(table, step));
        network.RecordGradients(commandBuffer);
        NeuralDispatch(commandBuffer, pipeline, fit.Adam(table, step));
        network.RecordWeights(commandBuffer, pipeline, false);
    });
    const float finalLoss = evaluateHeldOut();

    INFO("held-out relative L2: " << initialLoss << " before, " << finalLoss << " after " << FNeuralFit::steps
         << " steps (" << trainSeconds << " s)");
    INFO("training loss at steps 1 / 100 / 1000: " << fit.MeanLoss(commandPool, 1) << " / "
         << fit.MeanLoss(commandPool, 100) << " / " << fit.MeanLoss(commandPool, 1000));
    CHECK(std::isfinite(finalLoss));
    // 20 runs on an RTX 4070 ended between 1.7e-4 and 1.9e-3 (fp16 weights and activations); the bound
    // leaves a 10x margin and still fails a network that has not learned the function.
    CHECK(finalLoss < 2e-2f);
}

TEST_CASE_METHOD(EngineTestFixture, "Cooperative-vector MLP matches the scalar forward pass", "[GPU][Unit][Neural]")
{
    auto& renderer = engine_->GetRenderer();
    if (!renderer.SupportsNeuralShading())
    {
        SKIP("cooperative vectors are off: " << renderer.CooperativeVector().unsupportedReason);
    }
    auto& commandPool = renderer.CommandPool();
    Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline scalarPipeline(
        renderer.SwapChain(), neuralMlpScalarShader, sizeof(FNeuralMlpTestParams));
    Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline coopVecPipeline(
        renderer.SwapChain(), neuralMlpCoopVecShader, sizeof(FNeuralMlpTestParams));

    // The same untrained weights through both backends.
    FNeuralFit fit(commandPool);
    FNeuralCoopVecNetwork network(renderer, fit.params, fit.gradients);

    Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
    {
        NeuralDispatch(commandBuffer, scalarPipeline, fit.Evaluate(0));
    });
    const std::vector<float> scalar = fit.outputs.Read<float>(commandPool);
    Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
    {
        network.RecordWeights(commandBuffer, coopVecPipeline, true);
        NeuralDispatch(commandBuffer, coopVecPipeline, fit.Evaluate(network.TableAddress()));
    });
    const std::vector<float> coopVec = fit.outputs.Read<float>(commandPool);

    float worstRatio = 0.0f;
    size_t worst = 0;
    for (size_t i = 0; i < scalar.size(); ++i)
    {
        const float ratio = std::abs(coopVec[i] - scalar[i]) / (1e-2f * std::max(1.0f, std::abs(scalar[i])));
        if (ratio > worstRatio)
        {
            worstRatio = ratio;
            worst = i;
        }
    }
    INFO("worst output " << worst << ": scalar " << scalar[worst] << ", cooperative vectors " << coopVec[worst]
         << " (" << worstRatio << " of the tolerance 1e-2 * max(1, |y|))");
    CHECK(worstRatio <= 1.0f);
}

TEST_CASE_METHOD(EngineTestFixture, "Cooperative-vector matrix layouts round-trip", "[GPU][Unit][Neural]")
{
    auto& renderer = engine_->GetRenderer();
    if (!renderer.SupportsNeuralShading())
    {
        SKIP("cooperative vectors are off: " << renderer.CooperativeVector().unsupportedReason);
    }
    auto& commandPool = renderer.CommandPool();
    const auto matrices = Vulkan::NeuralMlpMatrices(neuralInputs, neuralHidden, neuralHiddenLayers, neuralOutputs);

    // fp16-exact values, so the conversion to fp16 rounds nothing and the round trip must return the very
    // bits: random signs and mantissas over exponents 2^-5 .. 2^5.
    std::vector<uint16_t> halfBits(neuralParamCount);
    std::vector<float> values(neuralParamCount);
    {
        std::mt19937 rng(23);
        std::uniform_int_distribution<uint32_t> sign(0, 1);
        std::uniform_int_distribution<uint32_t> exponent(10, 20);
        std::uniform_int_distribution<uint32_t> mantissa(0, 1023);
        for (int i = 0; i < neuralParamCount; ++i)
        {
            halfBits[i] = static_cast<uint16_t>((sign(rng) << 15) | (exponent(rng) << 10) | mantissa(rng));
            values[i] = NeuralHalfToFloat(halfBits[i]);
        }
    }
    FNeuralDeviceBuffer rowMajor(commandPool, "NeuralMlpTest RowMajor", values);

    struct FCase
    {
        const char* name;
        Vulkan::ECooperativeVectorComponent component;
        Vulkan::ECooperativeVectorLayout layout;
    };
    const FCase cases[] = {
        {"fp16 InferencingOptimal", Vulkan::ECooperativeVectorComponent::Float16, Vulkan::ECooperativeVectorLayout::InferencingOptimal},
        {"fp16 TrainingOptimal", Vulkan::ECooperativeVectorComponent::Float16, Vulkan::ECooperativeVectorLayout::TrainingOptimal},
        {"fp32 TrainingOptimal", Vulkan::ECooperativeVectorComponent::Float32, Vulkan::ECooperativeVectorLayout::TrainingOptimal},
    };
    for (const FCase& testCase : cases)
    {
        const bool half = testCase.component == Vulkan::ECooperativeVectorComponent::Float16;
        const uint32_t componentSize = half ? 2u : 4u;
        const Vulkan::CooperativeVectorMatrixPack pack(renderer.Device().Handle(), renderer.CooperativeVectorFunctions(),
                                                       matrices, testCase.component, testCase.layout);
        FNeuralDeviceBuffer packed(commandPool, "NeuralMlpTest Packed", pack.Size());
        FNeuralDeviceBuffer back(commandPool, "NeuralMlpTest Back", VkDeviceSize(neuralParamCount * componentSize));
        Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
        {
            pack.RecordFromRowMajor(commandBuffer, rowMajor.Address(), packed.Address());
            NeuralBarrier(commandBuffer);
            pack.RecordToRowMajor(commandBuffer, packed.Address(), back.Address());
            NeuralBarrier(commandBuffer);
        });

        INFO(testCase.name << ": " << pack.Size() << " bytes packed");
        for (const uint32_t offset : pack.Offsets())
        {
            CHECK(offset % 64 == 0);
        }
        size_t mismatches = 0;
        size_t firstMismatch = 0;
        const std::vector<uint16_t> backHalf = half ? back.Read<uint16_t>(commandPool) : std::vector<uint16_t>{};
        const std::vector<float> backFloat = half ? std::vector<float>{} : back.Read<float>(commandPool);
        for (const auto& matrix : matrices)
        {
            for (uint32_t i = matrix.rowMajorIndex; i < matrix.rowMajorIndex + matrix.rows * matrix.columns; ++i)
            {
                const bool same = half ? backHalf[i] == halfBits[i]
                                       : std::memcmp(&backFloat[i], &values[i], sizeof(float)) == 0;
                if (!same && mismatches++ == 0)
                {
                    firstMismatch = i;
                }
            }
        }
        INFO("first mismatch at element " << firstMismatch);
        CHECK(mismatches == 0);
    }
}
