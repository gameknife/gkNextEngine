#pragma once

#include "Engine/Vulkan/DebugUtilities.hpp"
#include "Engine/Vulkan/VulkanFwd.hpp"
#include <vector>

namespace Vulkan
{
    class Instance final
    {
    public:

        VULKAN_NON_COPIABLE(Instance)

        // minVersion must be available from the loader. The instance asks for preferredVersion when
        // the loader has it, and for the loader's own version (at least minVersion) when it does not.
        Instance(const Window& window, const std::vector<const char*>& validationLayers, uint32_t minVersion,
                 uint32_t preferredVersion, bool enableSynchronizationValidation = false);
        ~Instance();

        const class Window& Window() const { return window_; }
        // The apiVersion the instance was created with. A device may still report a lower one.
        uint32_t ApiVersion() const { return apiVersion_; }

        const std::vector<VkExtensionProperties>& Extensions() const { return extensions_; }
        const std::vector<VkLayerProperties>& Layers() const { return layers_; }
        const std::vector<VkPhysicalDevice>& PhysicalDevices() const { return physicalDevices_; }
        const std::vector<const char*>& ValidationLayers() const { return validationLayers_; }
        bool SupportsRayQuery() const;
        bool SupportsRayQuery(VkPhysicalDevice physicalDevice) const;

    private:

        void GetVulkanExtensions();
        void GetVulkanLayers();
        void GetVulkanPhysicalDevices();

        static uint32_t ResolveApiVersion(uint32_t minVersion, uint32_t preferredVersion);
        static void CheckVulkanValidationLayerSupport(const std::vector<const char*>& validationLayers);

        const class Window& window_;
        const std::vector<const char*> validationLayers_;
        uint32_t apiVersion_ = 0;

        VULKAN_HANDLE(VkInstance, instance_)

        std::vector<VkExtensionProperties> extensions_;
        std::vector<VkLayerProperties> layers_;
        std::vector<VkPhysicalDevice> physicalDevices_;
    };

}
