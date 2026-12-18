#include "Engine/Assets/GPU/Texture.hpp"
#include "Engine/Utilities/Exception.hpp"
#include "Engine/Common/CoreMinimal.hpp"

#include "Engine/Options.hpp"
#include "Engine/Runtime/Subsystems/TaskCoordinator.hpp"
#include "Engine/Assets/GPU/TextureImage.hpp"
#include "Engine/Assets/GPU/HdrTextureCache.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Engine/Vulkan/Device.hpp"
#include "Engine/Vulkan/GpuResources.hpp"
#include "Engine/Vulkan/DescriptorSystem.hpp"

namespace
{
    constexpr uint32_t kSampleTextureBinding = 0;
    constexpr uint32_t kStorageTextureBinding = 1;
    constexpr uint32_t kShadowMapBinding = 2;
    constexpr uint32_t kVolumeSampleTextureBinding = 3;
    constexpr uint32_t kVolumeStorageTextureBinding = 4;

    Assets::ITextureDecodeProvider* GTextureDecodeProvider = nullptr;

    bool IsVolumeImage(const Vulkan::ImageView& view)
    {
        return view.ViewType() == VK_IMAGE_VIEW_TYPE_3D;
    }

    uint32_t VolumeDescriptorIndex(uint32_t bindlessIdx)
    {
        const uint32_t volumeBase = static_cast<uint32_t>(Assets::Bindless::RES_VOLUME_BASE);
        const uint32_t volumeEnd = volumeBase + Assets::GlobalTexturePool::kMaxVolumeBindlessSlots;
        if (bindlessIdx < volumeBase || bindlessIdx >= volumeEnd)
        {
            Throw(std::invalid_argument(fmt::format(
                "3D bindless slot {} is outside the volume range [{}..{})",
                bindlessIdx, volumeBase, volumeEnd)));
        }
        return bindlessIdx - volumeBase;
    }

    bool ShouldEnableTextureWorkerUpload(const Vulkan::Device& device)
    {
        if (device.TransferFamilyIndex() == static_cast<int32_t>(device.GraphicsFamilyIndex()))
        {
            return false;
        }

        const bool validationEnabled = GOption && GOption->Validation;
        return !validationEnabled;
    }
}

namespace Assets
{
    struct TextureTaskContext
    {
        int32_t textureId;
        TextureImage* transferPtr;
        float elapsed;
        bool needFlushHDRSH;
        uint8_t hdrResidency;
        std::array<char, 256> outputInfo;
    };

    void GlobalTexturePool::SetDecodeProvider(ITextureDecodeProvider* provider)
    {
        GTextureDecodeProvider = provider;
    }

    ITextureDecodeProvider* GlobalTexturePool::GetDecodeProvider()
    {
        return GTextureDecodeProvider;
    }

    bool GlobalTexturePool::HasDecodeProvider()
    {
        return GTextureDecodeProvider != nullptr;
    }

    uint32_t GlobalTexturePool::LoadTexture(const std::string& filename, bool srgb)
    {
        return LoadTexture(filename, srgb, ETextureLifetime::ETL_Transient);
    }

    uint32_t GlobalTexturePool::LoadTexture(const std::string& filename, bool srgb, ETextureLifetime lifetime)
    {
        if (!HasDecodeProvider())
        {
            return GetInstance()->RequestNewTextureMemAsync(
                filename, "image/png", false, nullptr, 0, srgb, lifetime);
        }

        auto& pakSystem = Utilities::Package::FPackageFileSystem::GetInstance();
        if (!Utilities::FileHelper::IsAssetAvailable(filename))
        {
            SPDLOG_WARN("Texture '{}' is unavailable; using a placeholder texture.", filename);
            return GetInstance()->RequestNewTextureMemAsync(
                filename, "image/png", false, nullptr, 0, srgb, ETextureLifetime::ETL_Transient);
        }

        std::vector<uint8_t> data;
        if (!pakSystem.LoadFile(filename, data) || data.empty())
        {
            SPDLOG_WARN("Texture '{}' failed to load; using a placeholder texture.", filename);
            return GetInstance()->RequestNewTextureMemAsync(
                filename, "image/png", false, nullptr, 0, srgb, ETextureLifetime::ETL_Transient);
        }
        std::filesystem::path path(filename);
        std::string mime = std::string("image/") + path.extension().string().substr(1);
        return GetInstance()->RequestNewTextureMemAsync(
            filename, mime, false, data.data(), data.size(), srgb, lifetime);
    }

    uint32_t GlobalTexturePool::LoadTexture(const std::string& texname, const std::string& mime,
                                            const unsigned char* data, size_t bytelength, bool srgb)
    {
        return GetInstance()->RequestNewTextureMemAsync(
            texname, mime, false, data, bytelength, srgb, ETextureLifetime::ETL_Transient);
    }

    uint32_t GlobalTexturePool::LoadHDRTexture(const std::string& filename)
    {
        if (!HasDecodeProvider())
        {
            return GetInstance()->RequestNewTextureMemAsync(
                filename, "image/hdr", true, nullptr, 0, false, ETextureLifetime::ETL_Persistent);
        }

        auto& pakSystem = Utilities::Package::FPackageFileSystem::GetInstance();
        if (!Utilities::FileHelper::IsAssetAvailable(filename))
        {
            SPDLOG_WARN("HDR texture '{}' is unavailable; using a placeholder environment.", filename);
            return GetInstance()->RequestNewTextureMemAsync(
                filename, "image/hdr", true, nullptr, 0, false, ETextureLifetime::ETL_Persistent);
        }

        std::vector<uint8_t> data;
        const bool loaded = pakSystem.LoadFile(filename, data);
        if (!loaded || data.empty())
        {
            SPDLOG_WARN("HDR texture '{}' is unavailable; using a placeholder environment.", filename);
            return GetInstance()->RequestNewTextureMemAsync(
                filename, "image/hdr", true, nullptr, 0, false, ETextureLifetime::ETL_Persistent);
        }

        return GetInstance()->RequestNewTextureMemAsync(
            filename, "image/hdr", true, data.data(), data.size(), false, ETextureLifetime::ETL_Persistent);
    }

    TextureImage* GlobalTexturePool::GetTextureImage(uint32_t idx)
    {
        if (GetInstance()->textureImages_.size() > idx)
        {
            return GetInstance()->textureImages_[idx].get();
        }
        return nullptr;
    }

    TextureImage* GlobalTexturePool::GetTextureImageByName(const std::string& name)
    {
        uint32_t id = GetTextureIndexByName(name);
        if (id != static_cast<uint32_t>(-1))
        {
            return GetInstance()->textureImages_[id].get();
        }
        return nullptr;
    }

    uint32_t GlobalTexturePool::GetTextureIndexByName(const std::string& name)
    {
        if (GetInstance()->textureNameMap_.find(name) != GetInstance()->textureNameMap_.end())
        {
            return GetInstance()->textureNameMap_[name].GlobalIdx_;
        }
        return static_cast<uint32_t>(-1);
    }

    const FTextureCpuSource* GlobalTexturePool::GetTextureCpuSource(uint32_t idx)
    {
        if (!GetInstance())
        {
            return nullptr;
        }
        return GetInstance()->GetCpuSource(idx);
    }

    const FTextureCpuSource* GlobalTexturePool::GetCpuSource(uint32_t textureIdx) const
    {
        if (textureIdx >= textureCpuSources_.size() || textureCpuSources_[textureIdx].Bytes.empty())
        {
            return nullptr;
        }
        return &textureCpuSources_[textureIdx];
    }

    FTexturePoolCpuMemoryStats GlobalTexturePool::GetCpuMemoryStats() const
    {
        FTexturePoolCpuMemoryStats stats{};
        stats.poolMetadataBytes += static_cast<uint64_t>(textureImages_.capacity()) * sizeof(std::unique_ptr<TextureImage>);
        stats.poolMetadataBytes += static_cast<uint64_t>(textureCpuSources_.capacity()) * sizeof(FTextureCpuSource);
        stats.poolMetadataBytes += static_cast<uint64_t>(hdrSphericalHarmonics_.capacity()) * sizeof(SphericalHarmonics);
        stats.poolMetadataBytes += static_cast<uint64_t>(hdrTextureResidency_.capacity()) * sizeof(FHDRTextureResidencyState);
        stats.poolMetadataBytes += static_cast<uint64_t>(textureNameMap_.size()) * (sizeof(std::string) + sizeof(FTextureBindingGroup) + 32u);

        for (const auto& img : textureImages_)
        {
            if (img)
            {
                ++stats.loadedTextureCount;
                stats.poolMetadataBytes += 256u; // TextureImage + Vulkan wrappers
            }
        }
        for (const FTextureCpuSource& src : textureCpuSources_)
        {
            const uint64_t bytes = static_cast<uint64_t>(src.Bytes.capacity()) +
                                   static_cast<uint64_t>(src.TextureName.capacity()) +
                                   static_cast<uint64_t>(src.Mime.capacity());
            stats.cpuSourceBytes += bytes;
            if (!src.Bytes.empty())
            {
                ++stats.cpuSourceCount;
            }
        }
        return stats;
    }

    GlobalTexturePool::GlobalTexturePool(const Vulkan::Device& device, Vulkan::CommandPool& commandPool,
                                         Vulkan::CommandPool& commandPoolMt, const FBindlessProfile& profile,
                                         const bool supportsBCTextures) :
        device_(device),
        commandPool_(commandPool),
        mainThreadCommandPool_(commandPoolMt),
        textureWorkerUploadEnabled_(ShouldEnableTextureWorkerUpload(device)),
        profile_(profile),
        supportsBCTextures_(supportsBCTextures)
    {
        if (!textureWorkerUploadEnabled_)
        {
            SPDLOG_INFO("Texture uploads will run on the main thread because no dedicated transfer queue is available or validation mode is active");
        }

        std::vector<Vulkan::DescriptorBinding> descriptorBindings;
        const auto addBinding = [&descriptorBindings](uint32_t binding, uint32_t count, VkDescriptorType type)
        {
            if (count > 0)
            {
                descriptorBindings.push_back({binding, count, type, VK_SHADER_STAGE_ALL});
            }
        };
        addBinding(kShadowMapBinding, profile_.shadowMapSlots, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
        addBinding(kSampleTextureBinding, profile_.sampledTextureSlots, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
        addBinding(kStorageTextureBinding, profile_.storageTextureSlots, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
        addBinding(kVolumeSampleTextureBinding, profile_.volumeSlots, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
        addBinding(kVolumeStorageTextureBinding, profile_.volumeSlots, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
        SPDLOG_INFO("Bindless descriptor layout: sampled {}, storage {}, shadow {}, volume {} "
                    "(per-stage cost: {} combined image samplers, {} storage images); BC textures {}",
                    profile_.sampledTextureSlots, profile_.storageTextureSlots, profile_.shadowMapSlots,
                    profile_.volumeSlots, profile_.CombinedImageSamplers(), profile_.StorageImages(),
                    supportsBCTextures_ ? "supported" : "unsupported (transcoding to RGBA)");
        descriptorSetManager_.reset(new Vulkan::DescriptorSetManager(device, descriptorBindings, 1, true));

        hdrSphericalHarmonics_.resize(100);

        GlobalTexturePool::instance_ = this;

        CreateDefaultTextures();
    }

    GlobalTexturePool::~GlobalTexturePool()
    {
        defaultWhiteTexture_.reset();
        textureImages_.clear();
        descriptorSetManager_.reset();
        if (instance_ == this)
        {
            instance_ = nullptr;
        }
    }

    void GlobalTexturePool::BindTexture(uint32_t textureIdx, const TextureImage& textureImage)
    {
        BindSampleTexture(textureIdx, textureImage.ImageView(), textureImage.Sampler());
    }

    bool GlobalTexturePool::CanBindSlot(const uint32_t slot, const uint32_t declaredCount,
                                        const EBindingArray array) const
    {
        if (slot < declaredCount)
        {
            return true;
        }
        static constexpr std::array<const char*, static_cast<size_t>(EBindingArray::Count)> names{
            "sample texture", "storage texture", "shadow map", "volume sample", "volume storage",
        };
        const auto arrayIndex = static_cast<size_t>(array);
        if (!overflowReported_[arrayIndex].test_and_set(std::memory_order_relaxed))
        {
            SPDLOG_WARN("Bindless '{}' array holds {} descriptors; slot {} and any later one are not "
                        "bound under this profile.", names[arrayIndex], declaredCount, slot);
        }
        return false;
    }

    void GlobalTexturePool::BindSampleTexture(uint32_t textureIdx, const Vulkan::ImageView& view,
                                              const Vulkan::Sampler& sampler)
    {
        const bool isVolume = IsVolumeImage(view);
        if (!CanBindSlot(isVolume ? VolumeDescriptorIndex(textureIdx) : textureIdx,
                         isVolume ? profile_.volumeSlots : profile_.sampledTextureSlots,
                         isVolume ? EBindingArray::VolumeSample : EBindingArray::SampleTexture))
        {
            return;
        }

        auto& descriptorSets = descriptorSetManager_->DescriptorSets();
        const VkDescriptorImageInfo imageInfo{
            sampler.Handle(),
            view.Handle(),
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };
        std::vector<VkWriteDescriptorSet> descriptorWrites =
        {
            descriptorSets.Bind(0, isVolume ? kVolumeSampleTextureBinding : kSampleTextureBinding,
                                imageInfo, isVolume ? VolumeDescriptorIndex(textureIdx) : textureIdx, 1),
        };
        descriptorSets.UpdateDescriptors(0, descriptorWrites);
    }

    void GlobalTexturePool::BindDefaultSampleTexture(const uint32_t textureIdx)
    {
        if (defaultWhiteTexture_)
        {
            BindTexture(textureIdx, *defaultWhiteTexture_);
        }
    }

    void GlobalTexturePool::BindStorageTexture(uint32_t textureIdx, const Vulkan::ImageView& textureImage)
    {
        const bool isVolume = IsVolumeImage(textureImage);
        if (!CanBindSlot(isVolume ? VolumeDescriptorIndex(textureIdx) : textureIdx,
                         isVolume ? profile_.volumeSlots : profile_.storageTextureSlots,
                         isVolume ? EBindingArray::VolumeStorage : EBindingArray::StorageTexture))
        {
            return;
        }

        auto& descriptorSets = descriptorSetManager_->DescriptorSets();
        const VkDescriptorImageInfo imageInfo{
            VK_NULL_HANDLE,
            textureImage.Handle(),
            VK_IMAGE_LAYOUT_GENERAL,
        };
        std::vector<VkWriteDescriptorSet> descriptorWrites =
        {
            descriptorSets.Bind(0, isVolume ? kVolumeStorageTextureBinding : kStorageTextureBinding,
                                imageInfo, isVolume ? VolumeDescriptorIndex(textureIdx) : textureIdx, 1),
        };
        descriptorSets.UpdateDescriptors(0, descriptorWrites);
    }

    void GlobalTexturePool::BindShadowMap(uint32_t slot, const Vulkan::ImageView& view, const Vulkan::Sampler& sampler)
    {
        if (!CanBindSlot(slot, profile_.shadowMapSlots, EBindingArray::ShadowMap))
        {
            return;
        }

        auto& descriptorSets = descriptorSetManager_->DescriptorSets();
        const VkDescriptorImageInfo imageInfo{
            sampler.Handle(),
            view.Handle(),
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        };
        std::vector<VkWriteDescriptorSet> descriptorWrites =
        {
            descriptorSets.Bind(0, kShadowMapBinding, imageInfo, slot, 1),
        };
        descriptorSets.UpdateDescriptors(0, descriptorWrites);
    }

    uint32_t GlobalTexturePool::RegisterTexture(const std::string& textureName, std::unique_ptr<TextureImage> textureImage,
                                                ETextureLifetime lifetime)
    {
        if (!textureImage)
        {
            return static_cast<uint32_t>(-1);
        }

        textureImage->SetDebugName(fmt::format("Texture {}", textureName));

        uint32_t textureIdx = 0;
        auto textureIt = textureNameMap_.find(textureName);
        if (textureIt != textureNameMap_.end())
        {
            textureIdx = textureIt->second.GlobalIdx_;
            textureIt->second.Status_ = ETextureStatus::ETS_Loaded;
            textureIt->second.Lifetime_ = lifetime;
            if (textureImages_.size() <= textureIdx)
            {
                textureImages_.resize(static_cast<size_t>(textureIdx) + 1);
            }
            textureImages_[textureIdx] = std::move(textureImage);
        }
        else
        {
            textureIdx = static_cast<uint32_t>(textureImages_.size());
            if (profile_.bindsSceneTextures && textureIdx >= profile_.sceneTextureCapacity)
            {
                Throw(std::runtime_error(fmt::format(
                    "scene texture capacity exhausted ({} registered, limit {}) while registering '{}'. "
                    "Raise Bindless::RES_SCENE_TEXTURE_CAPACITY in assets/shaders/common/BindlessTexture.slang, "
                    "or FBindlessProfile::Compatibility() when running the compatibility profile.",
                    textureIdx, profile_.sceneTextureCapacity, textureName)));
            }
            textureNameMap_[textureName] = {textureIdx, ETextureStatus::ETS_Loaded, lifetime};
            textureImages_.push_back(std::move(textureImage));
        }

        BindTexture(textureIdx, *textureImages_[textureIdx]);
        return textureIdx;
    }

    void GlobalTexturePool::ReleaseTexture(uint32_t textureIdx)
    {
        if (textureIdx >= textureImages_.size() || !textureImages_[textureIdx])
        {
            return;
        }

        device_.WaitIdle();

        textureImages_[textureIdx].reset();
        BindDefaultSampleTexture(textureIdx);
        if (textureIdx < textureCpuSources_.size())
        {
            textureCpuSources_[textureIdx] = {};
        }

        std::erase_if(textureNameMap_, [textureIdx](const auto& item)
        {
            return item.second.GlobalIdx_ == textureIdx;
        });
    }

    uint32_t GlobalTexturePool::TryGetTextureIndex(const std::string& textureName) const
    {
        if (textureNameMap_.find(textureName) != textureNameMap_.end())
        {
            return textureNameMap_.at(textureName).GlobalIdx_;
        }
        return static_cast<uint32_t>(-1);
    }

    uint32_t GlobalTexturePool::RequestNewRawTextureAsync(const std::string& texname, uint32_t width, uint32_t height,
                                                          bool srgb, const unsigned char* rgbaPixels, size_t bytelength,
                                                          ETextureLifetime lifetime)
    {
        uint32_t newTextureIdx = 0;
        if (textureNameMap_.find(texname) != textureNameMap_.end())
        {
            if (textureNameMap_[texname].Status_ == ETextureStatus::ETS_Unloaded)
            {
                textureNameMap_[texname].Status_ = ETextureStatus::ETS_Loaded;
                textureNameMap_[texname].Lifetime_ = lifetime;
                newTextureIdx = textureNameMap_[texname].GlobalIdx_;
            }
            else
            {
                textureNameMap_[texname].Lifetime_ = lifetime;
                return textureNameMap_[texname].GlobalIdx_;
            }
        }
        else
        {
            const auto candidateIdx = static_cast<uint32_t>(textureImages_.size());
            if (profile_.bindsSceneTextures && candidateIdx >= profile_.sceneTextureCapacity)
            {
                Throw(std::runtime_error(fmt::format(
                    "scene texture capacity exhausted ({} registered, limit {}) while requesting '{}'. "
                    "Raise Bindless::RES_SCENE_TEXTURE_CAPACITY in assets/shaders/common/BindlessTexture.slang.",
                    candidateIdx, profile_.sceneTextureCapacity, texname)));
            }

            textureImages_.emplace_back(nullptr);
            newTextureIdx = candidateIdx;
            textureNameMap_[texname] = {newTextureIdx, ETextureStatus::ETS_Loaded, lifetime};
        }

        auto ownedPixels = std::make_shared<std::vector<uint8_t>>();
        if (rgbaPixels != nullptr && bytelength > 0)
        {
            ownedPixels->assign(rgbaPixels, rgbaPixels + bytelength);
        }

        auto rawUploadTask = [this, texname, width, height, srgb, newTextureIdx, ownedPixels](Tasks::ResTask& task)
        {
            TextureTaskContext taskContext{};
            const auto timer = std::chrono::high_resolution_clock::now();

            static constexpr std::array<uint8_t, 4> kPlaceholderPixel = {255, 255, 255, 255};
            const bool valid = !ownedPixels->empty() && width > 0 && height > 0;
            const uint32_t w = valid ? width : 1u;
            const uint32_t h = valid ? height : 1u;
            const uint8_t* ptr = valid ? ownedPixels->data() : kPlaceholderPixel.data();
            const uint32_t sz = valid ? static_cast<uint32_t>(ownedPixels->size())
                                      : static_cast<uint32_t>(kPlaceholderPixel.size());
            const VkFormat format = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;

            textureImages_[newTextureIdx] = std::make_unique<TextureImage>(commandPool_, w, h, 1, format, ptr, sz);
            textureImages_[newTextureIdx]->SetDebugName(fmt::format("Texture {}", texname));
            BindTexture(newTextureIdx, *textureImages_[newTextureIdx]);

            taskContext.textureId = static_cast<int32_t>(newTextureIdx);
            taskContext.needFlushHDRSH = false;
            taskContext.elapsed = std::chrono::duration<float, std::chrono::seconds::period>(
                std::chrono::high_resolution_clock::now() - timer).count();
            const std::string info = fmt::format("uploaded {} ({} x {} x 1) in {:.2f}ms",
                                                 texname, w, h, taskContext.elapsed * 1000.f);
            std::copy(info.begin(), info.begin() + std::min(info.size(), taskContext.outputInfo.size() - 1),
                      taskContext.outputInfo.data());
            task.SetContext(taskContext);
        };

        auto rawCompleteTask = [this](Tasks::ResTask& task)
        {
            TextureTaskContext taskContext{};
            task.GetContext(taskContext);
            textureImages_[taskContext.textureId]->MainThreadPostLoading(mainThreadCommandPool_);
            SPDLOG_INFO("{}", taskContext.outputInfo.data());
            pendingTextureLoads_.fetch_sub(1, std::memory_order_release);
        };

        pendingTextureLoads_.fetch_add(1, std::memory_order_relaxed);
        if (textureWorkerUploadEnabled_)
        {
            Tasks::TaskCoordinator::GetInstance()->AddTask(
                std::move(rawUploadTask), std::move(rawCompleteTask), 0, "Raw texture upload");
        }
        else
        {
            Tasks::TaskCoordinator::GetInstance()->AddMainThreadTask(
                std::move(rawUploadTask), std::move(rawCompleteTask), 0, "Raw texture upload");
        }

        return newTextureIdx;
    }

    uint32_t GlobalTexturePool::RequestNewTextureMemAsync(const std::string& texname, const std::string& mime, bool hdr,
                                                          const unsigned char* data, size_t bytelength, bool srgb,
                                                          ETextureLifetime lifetime)
    {
        uint32_t newTextureIdx = 0;
        if (textureNameMap_.find(texname) != textureNameMap_.end())
        {
            if (textureNameMap_[texname].Status_ == ETextureStatus::ETS_Unloaded)
            {
                textureNameMap_[texname].Status_ = ETextureStatus::ETS_Loaded;
                textureNameMap_[texname].Lifetime_ = lifetime;
                newTextureIdx = textureNameMap_[texname].GlobalIdx_;
            }
            else
            {
                textureNameMap_[texname].Lifetime_ = lifetime;
                return textureNameMap_[texname].GlobalIdx_;
            }
        }
        else
        {
            const auto candidateIdx = static_cast<uint32_t>(textureImages_.size());
            if (profile_.bindsSceneTextures && candidateIdx >= profile_.sceneTextureCapacity)
            {
                Throw(std::runtime_error(fmt::format(
                    "scene texture capacity exhausted ({} registered, limit {}) while requesting '{}'. "
                    "Raise Bindless::RES_SCENE_TEXTURE_CAPACITY in assets/shaders/common/BindlessTexture.slang.",
                    candidateIdx, profile_.sceneTextureCapacity, texname)));
            }

            textureImages_.emplace_back(nullptr);
            newTextureIdx = candidateIdx;
            textureNameMap_[texname] = {newTextureIdx, ETextureStatus::ETS_Loaded, lifetime};
        }

        uint8_t* copiedData = nullptr;
        if (bytelength > 0 && data != nullptr)
        {
            copiedData = new uint8_t[bytelength];
            memcpy(copiedData, data, bytelength);
        }
        if (textureCpuSources_.size() <= newTextureIdx)
        {
            textureCpuSources_.resize(static_cast<size_t>(newTextureIdx) + 1);
        }
        auto& cpuSource = textureCpuSources_[newTextureIdx];
        cpuSource.TextureName = texname;
        cpuSource.Mime = mime;
        cpuSource.Srgb = srgb;
        cpuSource.Hdr = hdr;
        cpuSource.Bytes.clear();
        if (copiedData && bytelength > 0)
        {
            cpuSource.Bytes.assign(copiedData, copiedData + bytelength);
        }

        const bool streamHDRAtLoad = hdr && hdrStreamingPolicy_ && hdrStreamingPolicy_();
        const EHDRTextureResidency initialHDRResidency =
            streamHDRAtLoad ? EHDRTextureResidency::LowestMip : EHDRTextureResidency::FullMip;
        if (hdr)
        {
            if (hdrTextureResidency_.size() <= newTextureIdx)
            {
                hdrTextureResidency_.resize(static_cast<size_t>(newTextureIdx) + 1);
            }
            auto& residency = hdrTextureResidency_[newTextureIdx];
            residency.TextureName = texname;
            residency.Lifetime = lifetime;
            residency.IsHDR = true;
            residency.Current = initialHDRResidency;
            residency.Target = initialHDRResidency;
            residency.Pending = true;
            residency.DemandFrames = 0;
            residency.LastTouchedFrame = 0;
        }

        auto textureLoadTask =
            [this, hdr, srgb, texname, mime, copiedData, bytelength, newTextureIdx, initialHDRResidency](Tasks::ResTask& task)
            {
                TextureTaskContext taskContext{};
                const auto timer = std::chrono::high_resolution_clock::now();

                int width = 1;
                int height = 1;
                uint32_t miplevel = 1;
                VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
                bool textureCreated = false;

                auto createHdrPlaceholderTexture = [&]()
                {
                    static constexpr std::array<float, 4> kPlaceholderHdrPixel = {0.18f, 0.18f, 0.18f, 1.0f};
                    width = 1;
                    height = 1;
                    miplevel = 1;
                    format = VK_FORMAT_R32G32B32A32_SFLOAT;
                    hdrSphericalHarmonics_[newTextureIdx] = {};
                    textureImages_[newTextureIdx] = std::make_unique<TextureImage>(
                        commandPool_, width, height, miplevel, format,
                        reinterpret_cast<const unsigned char*>(kPlaceholderHdrPixel.data()),
                        static_cast<uint32_t>(kPlaceholderHdrPixel.size() * sizeof(float)));
                    textureCreated = true;
                };

                ITextureDecodeProvider* decoder = GetDecodeProvider();
                if (hdr)
                {
                    if (decoder != nullptr)
                    {
                        const FHDRTexturePayload payload = decoder->LoadHdrTexture(texname, copiedData, bytelength);
                        width = payload.Width;
                        height = payload.Height;
                        miplevel = initialHDRResidency == EHDRTextureResidency::FullMip
                            ? std::max<uint32_t>(1, payload.MipLevels)
                            : 1;
                        format = payload.Format;
                        hdrSphericalHarmonics_[newTextureIdx] = payload.SH;
                        textureImages_[newTextureIdx] = CreateHDRTextureImage(commandPool_, payload, initialHDRResidency);
                        textureCreated = textureImages_[newTextureIdx] != nullptr;
                    }
                    if (!textureCreated)
                    {
                        createHdrPlaceholderTexture();
                    }
                }
                else
                {
                    FDecodedLdrTexture decoded{};
                    if (decoder != nullptr && copiedData != nullptr && bytelength > 0 &&
                        decoder->DecodeLdrTexture(texname, mime, copiedData, bytelength, srgb, supportsBCTextures_, decoded) &&
                        !decoded.Pixels.empty() && decoded.Width > 0 && decoded.Height > 0)
                    {
                        width = decoded.Width;
                        height = decoded.Height;
                        miplevel = std::max<uint32_t>(1, decoded.MipLevels);
                        format = decoded.Format;
                        textureImages_[newTextureIdx] = std::make_unique<TextureImage>(
                            commandPool_, width, height, miplevel, format,
                            decoded.Pixels.data(), static_cast<uint32_t>(decoded.Pixels.size()));
                        textureCreated = true;
                    }
                    else
                    {
                        static constexpr std::array<uint8_t, 4> kPlaceholderPixel = {255, 255, 255, 255};
                        width = 1;
                        height = 1;
                        miplevel = 1;
                        format = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
                        textureImages_[newTextureIdx] = std::make_unique<TextureImage>(
                            commandPool_, width, height, miplevel, format,
                            kPlaceholderPixel.data(), static_cast<uint32_t>(kPlaceholderPixel.size()));
                        textureCreated = true;
                    }
                }

                if (!textureCreated)
                {
                    throw std::runtime_error(fmt::format("failed to create texture '{}'", texname));
                }

                textureImages_[newTextureIdx]->SetDebugName(fmt::format("Texture {}", texname));
                BindTexture(newTextureIdx, *(textureImages_[newTextureIdx]));

                taskContext.textureId = static_cast<int32_t>(newTextureIdx);
                taskContext.needFlushHDRSH = hdr;
                taskContext.hdrResidency = static_cast<uint8_t>(initialHDRResidency);
                taskContext.elapsed = std::chrono::duration<float, std::chrono::seconds::period>(
                    std::chrono::high_resolution_clock::now() - timer).count();
                std::string info = hdr
                    ? fmt::format("loaded {} ({} x {} x {}, {}) in {:.2f}ms", texname, width, height, miplevel,
                                  HDRResidencyName(initialHDRResidency), taskContext.elapsed * 1000.f)
                    : fmt::format("loaded {} ({} x {} x {}) in {:.2f}ms", texname, width, height, miplevel,
                                  taskContext.elapsed * 1000.f);
                std::copy(info.begin(), info.begin() + std::min(info.size(), taskContext.outputInfo.size() - 1),
                          taskContext.outputInfo.data());
                task.SetContext(taskContext);
            };

        auto textureCompleteTask = [this, copiedData](Tasks::ResTask& task)
            {
                TextureTaskContext taskContext{};
                task.GetContext(taskContext);
                textureImages_[taskContext.textureId]->MainThreadPostLoading(mainThreadCommandPool_);
                SPDLOG_INFO("{}", taskContext.outputInfo.data());
                delete[] copiedData;

                if (taskContext.needFlushHDRSH)
                {
                    if (static_cast<size_t>(taskContext.textureId) < hdrTextureResidency_.size())
                    {
                        auto& residency = hdrTextureResidency_[taskContext.textureId];
                        residency.Current = static_cast<EHDRTextureResidency>(taskContext.hdrResidency);
                        residency.Target = residency.Current;
                        residency.Pending = false;
                    }
                    if (GlobalTexturePool::GetInstance()->hdrShUpdatedCallback_)
                    {
                        GlobalTexturePool::GetInstance()->hdrShUpdatedCallback_();
                    }
                }
                pendingTextureLoads_.fetch_sub(1, std::memory_order_release);
            };

        pendingTextureLoads_.fetch_add(1, std::memory_order_relaxed);
        if (textureWorkerUploadEnabled_)
        {
            Tasks::TaskCoordinator::GetInstance()->AddTask(
                std::move(textureLoadTask), std::move(textureCompleteTask), 0, "Texture load");
        }
        else
        {
            Tasks::TaskCoordinator::GetInstance()->AddMainThreadTask(
                std::move(textureLoadTask), std::move(textureCompleteTask), 0, "Texture load");
        }

        return newTextureIdx;
    }

    void GlobalTexturePool::TickHDRTextureResidency(
        uint32_t activeTextureIdx, bool hasSky, uint32_t frameIndex, bool streamingEnabled)
    {
        if (!HasDecodeProvider())
        {
            return;
        }

        if (!streamingEnabled)
        {
            for (uint32_t textureIdx = 0; textureIdx < hdrTextureResidency_.size(); ++textureIdx)
            {
                const auto& residency = hdrTextureResidency_[textureIdx];
                if (residency.IsHDR && !residency.Pending && residency.Current != EHDRTextureResidency::FullMip)
                {
                    QueueHDRTextureResidency(textureIdx, EHDRTextureResidency::FullMip);
                }
            }
            return;
        }

        for (uint32_t textureIdx = 0; textureIdx < hdrTextureResidency_.size(); ++textureIdx)
        {
            auto& residency = hdrTextureResidency_[textureIdx];
            if (!residency.IsHDR)
            {
                continue;
            }

            const bool touched = hasSky && textureIdx == activeTextureIdx;
            if (touched)
            {
                residency.DemandFrames =
                    (residency.LastTouchedFrame + 1 == frameIndex) ? residency.DemandFrames + 1 : 1;
                residency.LastTouchedFrame = frameIndex;

                if (!residency.Pending
                    && residency.Current == EHDRTextureResidency::LowestMip
                    && residency.DemandFrames >= kHdrTexturePromotionFrames)
                {
                    QueueHDRTextureResidency(textureIdx, EHDRTextureResidency::FullMip);
                }
                continue;
            }

            if (!residency.Pending
                && residency.Current == EHDRTextureResidency::FullMip
                && frameIndex > residency.LastTouchedFrame + kHdrTextureDemotionFrames)
            {
                QueueHDRTextureResidency(textureIdx, EHDRTextureResidency::LowestMip);
            }
        }
    }

    void GlobalTexturePool::QueueHDRTextureResidency(uint32_t textureIdx, EHDRTextureResidency targetResidency)
    {
        ITextureDecodeProvider* decoder = GetDecodeProvider();
        if (decoder == nullptr
            || textureIdx >= hdrTextureResidency_.size()
            || textureIdx >= textureImages_.size()
            || !hdrTextureResidency_[textureIdx].IsHDR)
        {
            return;
        }

        auto& residency = hdrTextureResidency_[textureIdx];
        if (residency.Pending || residency.Current == targetResidency)
        {
            return;
        }

        residency.Pending = true;
        residency.Target = targetResidency;
        const std::string textureName = residency.TextureName;

        auto sourceData = std::make_shared<std::vector<uint8_t>>();
        if (!std::filesystem::exists(HDRCacheFileName(textureName)))
        {
            Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(textureName, *sourceData);
        }

        auto textureResidencyTask =
            [this, decoder, textureIdx, textureName, targetResidency, sourceData](Tasks::ResTask& task)
            {
                TextureTaskContext taskContext{};
                const auto timer = std::chrono::high_resolution_clock::now();

                const uint8_t* data = sourceData->empty() ? nullptr : sourceData->data();
                const FHDRTexturePayload payload = decoder->LoadHdrTexture(textureName, data, sourceData->size());
                auto textureImage = CreateHDRTextureImage(commandPool_, payload, targetResidency);
                if (!textureImage)
                {
                    SPDLOG_WARN("HDR texture '{}' could not be re-created for residency change; keeping current image.",
                                textureName);
                    if (textureIdx < hdrTextureResidency_.size())
                    {
                        hdrTextureResidency_[textureIdx].Pending = false;
                    }
                    return;
                }
                textureImage->SetDebugName(fmt::format("Texture {}", textureName));

                device_.WaitIdle();
                textureImages_[textureIdx] = std::move(textureImage);
                hdrSphericalHarmonics_[textureIdx] = payload.SH;

                taskContext.textureId = static_cast<int32_t>(textureIdx);
                taskContext.needFlushHDRSH = true;
                taskContext.hdrResidency = static_cast<uint8_t>(targetResidency);
                taskContext.elapsed = std::chrono::duration<float, std::chrono::seconds::period>(
                    std::chrono::high_resolution_clock::now() - timer).count();
                const std::string info = fmt::format(
                    "[HDRTextureResidency] {} -> {} in {:.2f}ms",
                    textureName, HDRResidencyName(targetResidency), taskContext.elapsed * 1000.f);
                std::copy(info.begin(), info.begin() + std::min(info.size(), taskContext.outputInfo.size() - 1),
                          taskContext.outputInfo.data());
                task.SetContext(taskContext);
            };

        auto textureResidencyCompleteTask = [this](Tasks::ResTask& task)
            {
                TextureTaskContext taskContext{};
                task.GetContext(taskContext);
                const uint32_t textureIdx = static_cast<uint32_t>(taskContext.textureId);
                if (textureIdx < textureImages_.size() && textureImages_[textureIdx])
                {
                    textureImages_[textureIdx]->MainThreadPostLoading(mainThreadCommandPool_);
                    BindTexture(textureIdx, *textureImages_[textureIdx]);
                }

                if (textureIdx < hdrTextureResidency_.size())
                {
                    auto& residency = hdrTextureResidency_[textureIdx];
                    residency.Current = static_cast<EHDRTextureResidency>(taskContext.hdrResidency);
                    residency.Target = residency.Current;
                    residency.Pending = false;
                    if (residency.Current == EHDRTextureResidency::LowestMip)
                    {
                        residency.DemandFrames = 0;
                    }
                }

                SPDLOG_INFO("{}", taskContext.outputInfo.data());
                if (GlobalTexturePool::GetInstance()->hdrShUpdatedCallback_)
                {
                    GlobalTexturePool::GetInstance()->hdrShUpdatedCallback_();
                }
                pendingTextureLoads_.fetch_sub(1, std::memory_order_release);
            };

        pendingTextureLoads_.fetch_add(1, std::memory_order_relaxed);
        if (textureWorkerUploadEnabled_)
        {
            Tasks::TaskCoordinator::GetInstance()->AddTask(
                std::move(textureResidencyTask), std::move(textureResidencyCompleteTask), 0,
                "HDR texture residency");
        }
        else
        {
            Tasks::TaskCoordinator::GetInstance()->AddMainThreadTask(
                std::move(textureResidencyTask), std::move(textureResidencyCompleteTask), 0,
                "HDR texture residency");
        }
    }

    void GlobalTexturePool::FreeTransientTextures()
    {
        device_.WaitIdle();

        for (auto& textureGroup : textureNameMap_)
        {
            if (textureGroup.second.Lifetime_ == ETextureLifetime::ETL_Persistent)
            {
                continue;
            }

            const uint32_t textureIdx = textureGroup.second.GlobalIdx_;
            if (textureIdx >= textureImages_.size())
            {
                continue;
            }

            if (textureImages_[textureIdx])
            {
                textureImages_[textureIdx].reset();
                BindTexture(textureIdx, *defaultWhiteTexture_);
            }

            textureGroup.second.Status_ = ETextureStatus::ETS_Unloaded;
        }
    }

    void GlobalTexturePool::CreateDefaultTextures()
    {
        defaultWhiteTexture_ = std::make_unique<TextureImage>(commandPool_, 16, 16, 1, VK_FORMAT_R8G8B8A8_UNORM, nullptr, 0);
        defaultWhiteTexture_->SetDebugName("Texture DefaultWhite");
    }

    GlobalTexturePool* GlobalTexturePool::instance_ = nullptr;
}
