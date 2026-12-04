#pragma once

#include "Engine/Vulkan/DebugUtilities.hpp"
#include <string>
#include <vector>

// Older Vulkan headers (the Android NDK's) predate cooperative vectors; the probe then reports the
// feature as unavailable instead of failing to compile.
#if defined(VK_NV_cooperative_vector) && defined(VK_EXT_shader_replicated_composites)
#define GK_HAS_COOPERATIVE_VECTOR_HEADERS 1
#else
#define GK_HAS_COOPERATIVE_VECTOR_HEADERS 0
#endif

namespace Vulkan
{
    // VK_NV_cooperative_vector support for neural shading, decided once per physical device
    // (docs/designs/neural-radiance-cache-design.md §9). Cooperative-vector shaders are SPIR-V 1.6,
    // so both the instance and the device must be at Vulkan 1.3.
    struct CooperativeVectorCaps
    {
        // Every condition holds and the device was created with the features on.
        bool supported = false;
        // The first condition that failed, for the [Neural] log line; empty when supported.
        std::string unsupportedReason;

        // fp16 input x fp16 matrix + fp16 bias -> fp16, the forward pass.
        bool inferenceFloat16 = false;
        // That combination may also transpose its matrix, as the backward pass does (dx = W^T dy).
        bool transposeFloat16 = false;
        // Which matrix types outer-product / reduce-sum accumulation may target. Gradients accumulate
        // in fp32, so the fp32 one is required; fp16 accumulation is an M3 experiment.
        bool trainingFloat32Accumulation = false;
        bool trainingFloat16Accumulation = false;
        uint32_t maxComponents = 0;
        // Every combination the device lists, as "input/interpretation x matrix + bias -> result[, transposable]".
        std::vector<std::string> combinations;
    };

    // fp32 atomic add on storage buffers (VK_EXT_shader_atomic_float). Every neural training path
    // accumulates gradients with it, the scalar MLP backend included, so it is probed and enabled on its
    // own rather than only alongside cooperative vectors.
    bool ProbeBufferFloat32AtomicAdd(VkPhysicalDevice physicalDevice);

    CooperativeVectorCaps ProbeCooperativeVector(VkInstance instance, VkPhysicalDevice physicalDevice,
                                                 uint32_t instanceApiVersion, bool forceOff);

    // One line: on/off, the reason when off, the combinations NRC relies on and the accumulation types.
    std::string DescribeCooperativeVector(const CooperativeVectorCaps& caps);

    // The extensions and feature structs neural shading needs at vkCreateDevice: fp32 buffer atomics
    // where the device has them, and cooperative vectors where caps.supported. The object holds the
    // structs, so it must outlive the vkCreateDevice call it was chained into.
    class NeuralShadingFeatures final
    {
    public:
        // Appends the extensions, chains the features in front of next and returns the new head.
        void* Enable(const CooperativeVectorCaps& caps, bool bufferFloat32AtomicAdd,
                     std::vector<const char*>& extensions, void* next);

    private:
        VkPhysicalDeviceShaderAtomicFloatFeaturesEXT atomicFloat_{};
#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
        VkPhysicalDeviceCooperativeVectorFeaturesNV cooperativeVector_{};
        VkPhysicalDeviceShaderReplicatedCompositesFeaturesEXT replicatedComposites_{};
        VkPhysicalDeviceVulkanMemoryModelFeatures memoryModel_{};
#endif
    };

    // Device-level entry points for converting weight matrices between row-major and the opaque
    // inferencing / training layouts.
    struct CooperativeVectorProcedures
    {
#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
        PFN_vkCmdConvertCooperativeVectorMatrixNV cmdConvertMatrix = nullptr;
        PFN_vkConvertCooperativeVectorMatrixNV convertMatrix = nullptr;
#endif
        // False when any entry point is missing; the caller then treats the feature as unsupported.
        bool Load(VkDevice device);
    };

    enum class ECooperativeVectorLayout : uint32_t
    {
        RowMajor,
        InferencingOptimal,
        TrainingOptimal,
    };

    enum class ECooperativeVectorComponent : uint32_t
    {
        Float16,
        Float32,
    };

    // The weight matrices of one network in a cooperative-vector layout, converted from and back to the
    // network's authoritative row-major fp32 array with vkCmdConvertCooperativeVectorMatrixNV, the only
    // place the opaque layouts are produced or read (docs/designs/neural-radiance-cache-design.md §6).
    // Every matrix starts 64-byte aligned, as optimal layouts require; Offsets() goes to the shader.
    class CooperativeVectorMatrixPack final
    {
    public:
        struct Matrix
        {
            uint32_t rows = 0;    // outputs
            uint32_t columns = 0; // inputs
            // Element index of the matrix's first weight in the row-major array.
            uint32_t rowMajorIndex = 0;
        };

        // Asks the driver for each matrix's size in this component type and layout. Only valid where
        // cooperative vectors are supported.
        CooperativeVectorMatrixPack(VkDevice device, const CooperativeVectorProcedures& procedures,
                                    std::vector<Matrix> matrices, ECooperativeVectorComponent component,
                                    ECooperativeVectorLayout layout);

        VkDeviceSize Size() const { return size_; }
        // Byte offset of each matrix in the pack.
        const std::vector<uint32_t>& Offsets() const { return offsets_; }

        // Row-major fp32 array -> pack, converting to the pack's component type.
        void RecordFromRowMajor(VkCommandBuffer commandBuffer, VkDeviceAddress rowMajor, VkDeviceAddress pack) const;
        // Pack -> row-major array of the pack's component type (conversion only narrows, so an fp16 pack
        // comes back as fp16). Matrix i lands at rowMajorIndex times the component size.
        void RecordToRowMajor(VkCommandBuffer commandBuffer, VkDeviceAddress pack, VkDeviceAddress rowMajor) const;

    private:
        const CooperativeVectorProcedures* procedures_ = nullptr;
        std::vector<Matrix> matrices_;
        ECooperativeVectorComponent component_;
        ECooperativeVectorLayout layout_;
        std::vector<uint32_t> offsets_;
        std::vector<size_t> sizes_;
        VkDeviceSize size_ = 0;
    };

    // The weight matrices of NeuralMlp.slang's flat parameter layout, In -> Hidden x HiddenLayers -> Out:
    // layer after layer, each row-major weight matrix followed by its bias.
    std::vector<CooperativeVectorMatrixPack::Matrix> NeuralMlpMatrices(uint32_t inputs, uint32_t hidden,
                                                                       uint32_t hiddenLayers, uint32_t outputs);
}
