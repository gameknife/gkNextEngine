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
        // Which matrix types outer-product / reduce-sum accumulation may target.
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
}
