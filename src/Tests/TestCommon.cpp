#include "TestCommon.hpp"

#include "Modules/GltfLoader/GltfModule.hpp"
#include "Modules/TextureCodecs/TextureCodecsModule.hpp"
#include "Modules/DevTools/DevToolsDebugUiProvider.hpp"
#include "Modules/NextPhysics/NextPhysicsModule.hpp"
#include "Modules/NextValidation/NextValidationModule.hpp"
#include "Modules/SceneContent/SceneContentModule.hpp"
#include "Modules/SplatLoader/SplatModule.hpp"

#include "Engine/Vulkan/DebugUtilities.hpp"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <thread>
#include <vector>

namespace
{
    bool VulkanValidationRequested()
    {
        const char* value = std::getenv("GK_TEST_VULKAN_VALIDATION");
        return value != nullptr && std::strcmp(value, "1") == 0;
    }
}

// Define the global hook for creating the game instance.
// This is called by NextEngine internally.
std::unique_ptr<NextGameInstanceBase> CreateGameInstance(Vulkan::WindowConfig& config, Runtime::Config::Options& options, NextEngine* engine)
{
    return std::make_unique<TestGameInstance>(config, options, engine);
}

EngineTestFixture::EngineTestFixture()
{
    // Scene formats and external texture codecs are module-provided; tests need them for fixtures.
    Modules::TextureCodecs::Install();
    Modules::Gltf::Register();

    // Mock arguments
    // Using a minimal resolution to speed up tests, renderer=0 (usually path tracer or default)
    std::vector<const char*> argv = {
        "gkNextUnitTests",
        "--width=800",
        "--height=600",
        "--fastexit=false",
        "--no-shader-hotreload",
        "--disable-streamline",
        // Hidden window: tests render a real swapchain but should never pop a window or steal focus.
        "--hidden-window"
    };
    vulkanValidation_ = VulkanValidationRequested();
    if (vulkanValidation_)
    {
        argv.push_back("--validation");
        validationErrorsAtStart_ = Vulkan::ValidationErrorCount();
    }

    options_ = std::make_unique<Runtime::Config::Options>(static_cast<int>(argv.size()), argv.data());
    GOption = options_.get();

    engine_ = std::make_unique<NextEngine>(*GOption);
    Modules::SceneContent::Install(*engine_);
    Modules::NextValidation::Install(*engine_);
    DevTools::Install(*engine_);
    Modules::Splat::Install(*engine_);
    Modules::Physics::Install(*engine_);
    engine_->Start();
    
    // Warm up a bit to ensure resources are initialized
    Simulate(10);
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    Simulate(10);
}

EngineTestFixture::~EngineTestFixture()
{
    if (engine_)
    {
        engine_->End();
        engine_.reset();
    }
    // Clear the global pointer
    GOption = nullptr;
    options_.reset();

    // Skipped while unwinding: the test has already failed, and the [Vulkan][ERROR] lines are in the log.
    if (vulkanValidation_ && std::uncaught_exceptions() == 0)
    {
        const uint64_t validationErrors = Vulkan::ValidationErrorCount() - validationErrorsAtStart_;
        INFO("Vulkan validation errors (see the [Vulkan][ERROR] lines in the log): " << validationErrors);
        CHECK(validationErrors == 0);
    }
}

void EngineTestFixture::Simulate(int frames)
{
    if (!engine_) return;
    for (int i = 0; i < frames; ++i)
    {
        engine_->Tick(true);
    }
}
