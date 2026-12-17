#include "Engine/Rendering/BuiltinRendererProviders.hpp"

#include "Engine/Rendering/Interface/IAtmosphereSubsystem.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Rendering/Atmosphere/AtmosphereSubsystem.hpp"
#include "Engine/Rendering/Compatibility/CompatibilityRenderer.hpp"
#include "Engine/Rendering/PathTracing/PathTracingLiteRenderer.hpp"
#include "Engine/Rendering/PathTracing/PathTracingRenderer.hpp"
#include "Engine/Rendering/SoftwareModern/SoftwareModernRenderer.hpp"
#include "Engine/Rendering/SoftwareTracing/SoftwareTracingRenderer.hpp"
#include "Engine/Rendering/VoxelTracing/VoxelTracingRenderer.hpp"

namespace
{
    template <typename T>
    std::unique_ptr<Vulkan::LogicRendererBase> CreateLogicRenderer(
        Vulkan::VulkanBaseRenderer& renderer)
    {
        return std::make_unique<T>(renderer);
    }

    template <Vulkan::SoftwareModern::EIndirectLighting Indirect>
    std::unique_ptr<Vulkan::LogicRendererBase> CreateSoftwareModernRenderer(
        Vulkan::VulkanBaseRenderer& renderer)
    {
        return std::make_unique<Vulkan::SoftwareModern::SoftwareModernRenderer>(renderer, Indirect);
    }

    std::unique_ptr<Rendering::Atmosphere::IAtmosphereSubsystem> CreateAtmosphere(
        Vulkan::VulkanBaseRenderer& renderer)
    {
        return std::make_unique<Rendering::Atmosphere::AtmosphereSubsystem>(renderer);
    }
}

namespace Vulkan
{
    void RegisterBuiltinRendererProviders()
    {
        RegisterLogicRendererFactory(
            ERT_PathTracing, &CreateLogicRenderer<PathTracing::PathTracingRenderer>);
        RegisterLogicRendererFactory(
            ERT_PathTracingLite, &CreateLogicRenderer<PathTracing::PathTracingLiteRenderer>);
        RegisterLogicRendererFactory(
            ERT_SoftwareTracing, &CreateLogicRenderer<SoftwareTracing::SoftwareTracingRenderer>);
        RegisterLogicRendererFactory(
            ERT_SoftwareModern,
            &CreateSoftwareModernRenderer<SoftwareModern::EIndirectLighting::AmbientCube>);
        RegisterLogicRendererFactory(
            ERT_VoxelTracing, &CreateLogicRenderer<VoxelTracing::VoxelTracingRenderer>);
        RegisterLogicRendererFactory(
            ERT_SoftwareModernNoAmbient,
            &CreateSoftwareModernRenderer<SoftwareModern::EIndirectLighting::Sky>);
        RegisterLogicRendererFactory(
            ERT_Compatibility, &CreateLogicRenderer<Compatibility::CompatibilityRenderer>);
        Rendering::Atmosphere::RegisterAtmosphereSubsystemFactory(&CreateAtmosphere);
    }
}
