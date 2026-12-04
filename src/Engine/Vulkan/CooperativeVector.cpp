#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Vulkan/CooperativeVector.hpp"

#include <algorithm>
#include <cstring>

namespace Vulkan
{

namespace
{
    bool ListsExtension(const std::vector<VkExtensionProperties>& extensions, const char* name)
    {
        return std::any_of(extensions.begin(), extensions.end(),
                           [name](const VkExtensionProperties& extension)
                           {
                               return std::strcmp(extension.extensionName, name) == 0;
                           });
    }

    void AppendExtension(std::vector<const char*>& extensions, const char* name)
    {
        const bool listed = std::any_of(extensions.begin(), extensions.end(),
                                        [name](const char* existing) { return std::strcmp(existing, name) == 0; });
        if (!listed)
        {
            extensions.push_back(name);
        }
    }

#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
    // Training accumulates gradients with fp32 atomics, so the atomic-float extension is a condition too;
    // NeuralShadingFeatures enables it on its own (bufferFloat32AtomicAdd).
    constexpr const char* cooperativeVectorExtensions[] = {
        VK_NV_COOPERATIVE_VECTOR_EXTENSION_NAME,
        VK_EXT_SHADER_REPLICATED_COMPOSITES_EXTENSION_NAME,
        VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME,
    };

    std::string CooperativeVectorComponentName(const VkComponentTypeKHR type)
    {
        switch (static_cast<uint32_t>(type))
        {
            case VK_COMPONENT_TYPE_FLOAT16_KHR: return "f16";
            case VK_COMPONENT_TYPE_FLOAT32_KHR: return "f32";
            case VK_COMPONENT_TYPE_FLOAT64_KHR: return "f64";
            case VK_COMPONENT_TYPE_SINT8_KHR: return "s8";
            case VK_COMPONENT_TYPE_SINT16_KHR: return "s16";
            case VK_COMPONENT_TYPE_SINT32_KHR: return "s32";
            case VK_COMPONENT_TYPE_SINT64_KHR: return "s64";
            case VK_COMPONENT_TYPE_UINT8_KHR: return "u8";
            case VK_COMPONENT_TYPE_UINT16_KHR: return "u16";
            case VK_COMPONENT_TYPE_UINT32_KHR: return "u32";
            case VK_COMPONENT_TYPE_UINT64_KHR: return "u64";
            case VK_COMPONENT_TYPE_SINT8_PACKED_NV: return "s8packed";
            case VK_COMPONENT_TYPE_UINT8_PACKED_NV: return "u8packed";
            // The fp8 / bf16 enumerants were renamed between header versions; match on the values.
            case 1000141000u: return "bf16";
            case 1000491002u: return "e4m3";
            case 1000491003u: return "e5m2";
            default: return fmt::format("type{}", static_cast<uint32_t>(type));
        }
    }

    bool IsFloat16(const VkComponentTypeKHR type)
    {
        return type == VK_COMPONENT_TYPE_FLOAT16_KHR;
    }
#endif
}

bool ProbeBufferFloat32AtomicAdd(VkPhysicalDevice physicalDevice)
{
    const auto extensions = GetEnumerateVector(physicalDevice, static_cast<const char*>(nullptr),
                                               vkEnumerateDeviceExtensionProperties);
    if (!ListsExtension(extensions, VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME))
    {
        return false;
    }
    VkPhysicalDeviceShaderAtomicFloatFeaturesEXT atomicFloatFeatures{};
    atomicFloatFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &atomicFloatFeatures;
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);
    return atomicFloatFeatures.shaderBufferFloat32AtomicAdd == VK_TRUE;
}

CooperativeVectorCaps ProbeCooperativeVector(VkInstance instance, VkPhysicalDevice physicalDevice,
                                             const uint32_t instanceApiVersion, const bool forceOff)
{
    CooperativeVectorCaps caps;
    const auto unsupported = [&caps](std::string reason)
    {
        caps.supported = false;
        caps.unsupportedReason = std::move(reason);
        return caps;
    };

    if (forceOff)
    {
        return unsupported("disabled by --forcenoneural");
    }

#if !GK_HAS_COOPERATIVE_VECTOR_HEADERS
    (void)instance;
    (void)physicalDevice;
    (void)instanceApiVersion;
    return unsupported("built against Vulkan headers without VK_NV_cooperative_vector");
#else
    // Cooperative-vector modules are SPIR-V 1.6, which Vulkan only accepts from 1.3 on.
    if (instanceApiVersion < VK_API_VERSION_1_3)
    {
        return unsupported(fmt::format("instance API {} is below 1.3", to_string(Version(instanceApiVersion))));
    }
    VkPhysicalDeviceProperties deviceProperties{};
    vkGetPhysicalDeviceProperties(physicalDevice, &deviceProperties);
    if (deviceProperties.apiVersion < VK_API_VERSION_1_3)
    {
        return unsupported(fmt::format("device API {} is below 1.3", to_string(Version(deviceProperties.apiVersion))));
    }

    // Feature structs of an extension the device lacks may not be queried, so extensions go first.
    const auto extensions = GetEnumerateVector(physicalDevice, static_cast<const char*>(nullptr),
                                               vkEnumerateDeviceExtensionProperties);
    for (const char* name : cooperativeVectorExtensions)
    {
        if (!ListsExtension(extensions, name))
        {
            return unsupported(fmt::format("{} is not available", name));
        }
    }

    VkPhysicalDeviceCooperativeVectorFeaturesNV cooperativeVectorFeatures{};
    cooperativeVectorFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_VECTOR_FEATURES_NV;
    VkPhysicalDeviceShaderReplicatedCompositesFeaturesEXT replicatedCompositesFeatures{};
    replicatedCompositesFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_REPLICATED_COMPOSITES_FEATURES_EXT;
    replicatedCompositesFeatures.pNext = &cooperativeVectorFeatures;
    VkPhysicalDeviceShaderAtomicFloatFeaturesEXT atomicFloatFeatures{};
    atomicFloatFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT;
    atomicFloatFeatures.pNext = &replicatedCompositesFeatures;
    VkPhysicalDeviceVulkanMemoryModelFeatures memoryModelFeatures{};
    memoryModelFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_MEMORY_MODEL_FEATURES;
    memoryModelFeatures.pNext = &atomicFloatFeatures;
    VkPhysicalDeviceShaderFloat16Int8Features float16Features{};
    float16Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;
    float16Features.pNext = &memoryModelFeatures;
    VkPhysicalDevice16BitStorageFeatures storage16BitFeatures{};
    storage16BitFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_16BIT_STORAGE_FEATURES;
    storage16BitFeatures.pNext = &float16Features;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &storage16BitFeatures;
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

    VkPhysicalDeviceCooperativeVectorPropertiesNV cooperativeVectorProperties{};
    cooperativeVectorProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_VECTOR_PROPERTIES_NV;
    VkPhysicalDeviceProperties2 properties2{};
    properties2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    properties2.pNext = &cooperativeVectorProperties;
    vkGetPhysicalDeviceProperties2(physicalDevice, &properties2);
    caps.trainingFloat32Accumulation = cooperativeVectorProperties.cooperativeVectorTrainingFloat32Accumulation;
    caps.trainingFloat16Accumulation = cooperativeVectorProperties.cooperativeVectorTrainingFloat16Accumulation;
    caps.maxComponents = cooperativeVectorProperties.maxCooperativeVectorComponents;

    const auto getCombinations = reinterpret_cast<PFN_vkGetPhysicalDeviceCooperativeVectorPropertiesNV>(
        vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceCooperativeVectorPropertiesNV"));
    if (getCombinations != nullptr)
    {
        uint32_t count = 0;
        if (getCombinations(physicalDevice, &count, nullptr) == VK_SUCCESS)
        {
            VkCooperativeVectorPropertiesNV blank{};
            blank.sType = VK_STRUCTURE_TYPE_COOPERATIVE_VECTOR_PROPERTIES_NV;
            std::vector<VkCooperativeVectorPropertiesNV> combinations(count, blank);
            const VkResult result = getCombinations(physicalDevice, &count, combinations.data());
            combinations.resize(result == VK_SUCCESS || result == VK_INCOMPLETE ? count : 0);
            for (const auto& combination : combinations)
            {
                caps.combinations.push_back(fmt::format(
                    "{}/{} x {} + {} -> {}{}",
                    CooperativeVectorComponentName(combination.inputType),
                    CooperativeVectorComponentName(combination.inputInterpretation),
                    CooperativeVectorComponentName(combination.matrixInterpretation),
                    CooperativeVectorComponentName(combination.biasInterpretation),
                    CooperativeVectorComponentName(combination.resultType),
                    combination.transpose ? ", transposable" : ""));

                // `transpose` says the combination's opaque-layout matrices may also be transposed; it
                // is a capability of the row, not a separate transposed-only row.
                const bool float16Multiply = IsFloat16(combination.inputType) &&
                    IsFloat16(combination.inputInterpretation) && IsFloat16(combination.matrixInterpretation) &&
                    IsFloat16(combination.resultType) && IsFloat16(combination.biasInterpretation);
                if (float16Multiply)
                {
                    caps.inferenceFloat16 = true;
                    caps.transposeFloat16 = caps.transposeFloat16 || combination.transpose;
                }
            }
        }
    }

    if (!cooperativeVectorFeatures.cooperativeVector || !cooperativeVectorFeatures.cooperativeVectorTraining)
    {
        return unsupported("the cooperativeVector / cooperativeVectorTraining features are off");
    }
    if ((cooperativeVectorProperties.cooperativeVectorSupportedStages & VK_SHADER_STAGE_COMPUTE_BIT) == 0)
    {
        return unsupported("cooperative vectors are not supported in compute shaders");
    }
    if (!replicatedCompositesFeatures.shaderReplicatedComposites)
    {
        return unsupported("shaderReplicatedComposites is off");
    }
    if (!atomicFloatFeatures.shaderBufferFloat32AtomicAdd)
    {
        return unsupported("shaderBufferFloat32AtomicAdd is off");
    }
    // Cooperative-vector modules declare the Vulkan memory model, under which device-scope atomics
    // (gradient accumulation) also need the device-scope capability.
    if (!memoryModelFeatures.vulkanMemoryModel || !memoryModelFeatures.vulkanMemoryModelDeviceScope)
    {
        return unsupported("vulkanMemoryModel / vulkanMemoryModelDeviceScope is off");
    }
    // The engine enables both wherever the device has them; fp16 weights and biases are stored to buffers.
    if (!float16Features.shaderFloat16 || !storage16BitFeatures.storageBuffer16BitAccess)
    {
        return unsupported("shaderFloat16 / storageBuffer16BitAccess is off");
    }
    if (getCombinations == nullptr)
    {
        return unsupported("vkGetPhysicalDeviceCooperativeVectorPropertiesNV is unavailable");
    }
    if (!caps.inferenceFloat16)
    {
        return unsupported("no fp16 x fp16 + fp16 -> fp16 combination");
    }
    if (!caps.transposeFloat16)
    {
        return unsupported("the fp16 combination cannot transpose its matrix");
    }
    if (!caps.trainingFloat32Accumulation)
    {
        return unsupported("training cannot accumulate into fp32 matrices");
    }

    caps.supported = true;
    return caps;
#endif
}

std::string DescribeCooperativeVector(const CooperativeVectorCaps& caps)
{
    if (!caps.supported)
    {
        return fmt::format("[Neural] cooperative vectors off: {}", caps.unsupportedReason);
    }
    return fmt::format(
        "[Neural] cooperative vectors on: fp16 inference, fp16 transpose; training accumulation fp32 {}, fp16 {}; "
        "max {} components; {} combinations",
        caps.trainingFloat32Accumulation ? "yes" : "no", caps.trainingFloat16Accumulation ? "yes" : "no",
        caps.maxComponents, caps.combinations.size());
}

void* NeuralShadingFeatures::Enable(const CooperativeVectorCaps& caps, const bool bufferFloat32AtomicAdd,
                                    std::vector<const char*>& extensions, void* next)
{
    // Cooperative vectors were only reported supported after the same atomic check passed.
    if (bufferFloat32AtomicAdd || caps.supported)
    {
        AppendExtension(extensions, VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME);
        atomicFloat_ = {};
        atomicFloat_.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT;
        atomicFloat_.pNext = next;
        atomicFloat_.shaderBufferFloat32AtomicAdd = VK_TRUE;
        next = &atomicFloat_;
    }

#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
    if (!caps.supported)
    {
        return next;
    }

    AppendExtension(extensions, VK_NV_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AppendExtension(extensions, VK_EXT_SHADER_REPLICATED_COMPOSITES_EXTENSION_NAME);

    memoryModel_ = {};
    memoryModel_.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_MEMORY_MODEL_FEATURES;
    memoryModel_.pNext = next;
    memoryModel_.vulkanMemoryModel = VK_TRUE;
    memoryModel_.vulkanMemoryModelDeviceScope = VK_TRUE;

    replicatedComposites_ = {};
    replicatedComposites_.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_REPLICATED_COMPOSITES_FEATURES_EXT;
    replicatedComposites_.pNext = &memoryModel_;
    replicatedComposites_.shaderReplicatedComposites = VK_TRUE;

    cooperativeVector_ = {};
    cooperativeVector_.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_VECTOR_FEATURES_NV;
    cooperativeVector_.pNext = &replicatedComposites_;
    cooperativeVector_.cooperativeVector = VK_TRUE;
    cooperativeVector_.cooperativeVectorTraining = VK_TRUE;
    return &cooperativeVector_;
#else
    return next;
#endif
}

#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
namespace
{
    VkComponentTypeKHR ComponentType(const ECooperativeVectorComponent component)
    {
        return component == ECooperativeVectorComponent::Float16 ? VK_COMPONENT_TYPE_FLOAT16_KHR
                                                                 : VK_COMPONENT_TYPE_FLOAT32_KHR;
    }

    uint32_t ComponentSize(const ECooperativeVectorComponent component)
    {
        return component == ECooperativeVectorComponent::Float16 ? 2u : 4u;
    }

    VkCooperativeVectorMatrixLayoutNV MatrixLayout(const ECooperativeVectorLayout layout)
    {
        switch (layout)
        {
            case ECooperativeVectorLayout::InferencingOptimal: return VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_INFERENCING_OPTIMAL_NV;
            case ECooperativeVectorLayout::TrainingOptimal: return VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_TRAINING_OPTIMAL_NV;
            default: return VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_ROW_MAJOR_NV;
        }
    }
}
#endif

CooperativeVectorMatrixPack::CooperativeVectorMatrixPack(VkDevice device, const CooperativeVectorProcedures& procedures,
                                                         std::vector<Matrix> matrices,
                                                         const ECooperativeVectorComponent component,
                                                         const ECooperativeVectorLayout layout) :
    procedures_(&procedures), matrices_(std::move(matrices)), component_(component), layout_(layout)
{
#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
    constexpr VkDeviceSize optimalAlignment = 64;
    for (const Matrix& matrix : matrices_)
    {
        size_t size = 0;
        VkConvertCooperativeVectorMatrixInfoNV info{};
        info.sType = VK_STRUCTURE_TYPE_CONVERT_COOPERATIVE_VECTOR_MATRIX_INFO_NV;
        info.srcSize = static_cast<size_t>(matrix.rows) * matrix.columns * sizeof(float);
        info.pDstSize = &size;
        info.srcComponentType = VK_COMPONENT_TYPE_FLOAT32_KHR;
        info.dstComponentType = ComponentType(component_);
        info.numRows = matrix.rows;
        info.numColumns = matrix.columns;
        info.srcLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_ROW_MAJOR_NV;
        info.srcStride = static_cast<size_t>(matrix.columns) * sizeof(float);
        info.dstLayout = MatrixLayout(layout_);
        info.dstStride = static_cast<size_t>(matrix.columns) * ComponentSize(component_);
        // A null destination asks for the size only.
        Check(procedures_->convertMatrix(device, &info), "query cooperative-vector matrix size");

        size_ = (size_ + optimalAlignment - 1) / optimalAlignment * optimalAlignment;
        offsets_.push_back(static_cast<uint32_t>(size_));
        sizes_.push_back(size);
        size_ += size;
    }
#else
    (void)device;
#endif
}

void CooperativeVectorMatrixPack::RecordFromRowMajor(VkCommandBuffer commandBuffer, const VkDeviceAddress rowMajor,
                                                     const VkDeviceAddress pack) const
{
#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
    std::vector<size_t> dstSizes = sizes_;
    std::vector<VkConvertCooperativeVectorMatrixInfoNV> infos(matrices_.size());
    for (size_t i = 0; i < matrices_.size(); ++i)
    {
        const Matrix& matrix = matrices_[i];
        VkConvertCooperativeVectorMatrixInfoNV& info = infos[i];
        info.sType = VK_STRUCTURE_TYPE_CONVERT_COOPERATIVE_VECTOR_MATRIX_INFO_NV;
        info.srcSize = static_cast<size_t>(matrix.rows) * matrix.columns * sizeof(float);
        info.srcData.deviceAddress = rowMajor + static_cast<VkDeviceAddress>(matrix.rowMajorIndex) * sizeof(float);
        info.pDstSize = &dstSizes[i];
        info.dstData.deviceAddress = pack + offsets_[i];
        info.srcComponentType = VK_COMPONENT_TYPE_FLOAT32_KHR;
        info.dstComponentType = ComponentType(component_);
        info.numRows = matrix.rows;
        info.numColumns = matrix.columns;
        info.srcLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_ROW_MAJOR_NV;
        info.srcStride = static_cast<size_t>(matrix.columns) * sizeof(float);
        info.dstLayout = MatrixLayout(layout_);
        info.dstStride = static_cast<size_t>(matrix.columns) * ComponentSize(component_);
    }
    procedures_->cmdConvertMatrix(commandBuffer, static_cast<uint32_t>(infos.size()), infos.data());
#else
    (void)commandBuffer;
    (void)rowMajor;
    (void)pack;
#endif
}

void CooperativeVectorMatrixPack::RecordToRowMajor(VkCommandBuffer commandBuffer, const VkDeviceAddress pack,
                                                   const VkDeviceAddress rowMajor) const
{
#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
    const uint32_t componentSize = ComponentSize(component_);
    std::vector<size_t> dstSizes(matrices_.size());
    std::vector<VkConvertCooperativeVectorMatrixInfoNV> infos(matrices_.size());
    for (size_t i = 0; i < matrices_.size(); ++i)
    {
        const Matrix& matrix = matrices_[i];
        dstSizes[i] = static_cast<size_t>(matrix.rows) * matrix.columns * componentSize;
        VkConvertCooperativeVectorMatrixInfoNV& info = infos[i];
        info.sType = VK_STRUCTURE_TYPE_CONVERT_COOPERATIVE_VECTOR_MATRIX_INFO_NV;
        info.srcSize = sizes_[i];
        info.srcData.deviceAddress = pack + offsets_[i];
        info.pDstSize = &dstSizes[i];
        info.dstData.deviceAddress = rowMajor + static_cast<VkDeviceAddress>(matrix.rowMajorIndex) * componentSize;
        info.srcComponentType = ComponentType(component_);
        info.dstComponentType = ComponentType(component_);
        info.numRows = matrix.rows;
        info.numColumns = matrix.columns;
        info.srcLayout = MatrixLayout(layout_);
        info.srcStride = static_cast<size_t>(matrix.columns) * componentSize;
        info.dstLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_ROW_MAJOR_NV;
        info.dstStride = static_cast<size_t>(matrix.columns) * componentSize;
    }
    procedures_->cmdConvertMatrix(commandBuffer, static_cast<uint32_t>(infos.size()), infos.data());
#else
    (void)commandBuffer;
    (void)pack;
    (void)rowMajor;
#endif
}

std::vector<CooperativeVectorMatrixPack::Matrix> NeuralMlpMatrices(const uint32_t inputs, const uint32_t hidden,
                                                                   const uint32_t hiddenLayers, const uint32_t outputs)
{
    std::vector<CooperativeVectorMatrixPack::Matrix> matrices;
    uint32_t index = 0;
    const auto addLayer = [&](uint32_t layerInputs, uint32_t layerOutputs)
    {
        matrices.push_back({layerOutputs, layerInputs, index});
        index += layerInputs * layerOutputs + layerOutputs;
    };
    addLayer(inputs, hidden);
    for (uint32_t layer = 1; layer < hiddenLayers; ++layer)
    {
        addLayer(hidden, hidden);
    }
    addLayer(hidden, outputs);
    return matrices;
}

bool CooperativeVectorProcedures::Load(VkDevice device)
{
#if GK_HAS_COOPERATIVE_VECTOR_HEADERS
    cmdConvertMatrix = reinterpret_cast<PFN_vkCmdConvertCooperativeVectorMatrixNV>(
        vkGetDeviceProcAddr(device, "vkCmdConvertCooperativeVectorMatrixNV"));
    convertMatrix = reinterpret_cast<PFN_vkConvertCooperativeVectorMatrixNV>(
        vkGetDeviceProcAddr(device, "vkConvertCooperativeVectorMatrixNV"));
    return cmdConvertMatrix != nullptr && convertMatrix != nullptr;
#else
    (void)device;
    return false;
#endif
}

}
