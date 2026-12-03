#pragma once

#include <catch2/catch_all.hpp>
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/GameInstance.hpp"
#include "Engine/Options.hpp"
#include <memory>

// Common Test Game Instance that does nothing but allows the engine to run
class TestGameInstance : public NextGameInstanceBase
{
public:
    using NextGameInstanceBase::NextGameInstanceBase;
    void OnInit() override {}
    void OnTick(double deltaSeconds) override {}
    void OnDestroy() override {}
    bool OnRenderUI() override { return false; }
};

// Fixture for integration tests requiring the full engine.
//
// GK_TEST_VULKAN_VALIDATION=1 runs every such test under the Khronos validation layer and fails a
// test that produces a validation error (counted from construction to the end of engine shutdown).
class EngineTestFixture
{
protected:
    std::unique_ptr<Runtime::Config::Options> options_;
    std::unique_ptr<NextEngine> engine_;

private:
    bool vulkanValidation_ = false;
    uint64_t validationErrorsAtStart_ = 0;

public:
    EngineTestFixture();
    virtual ~EngineTestFixture();

    void Simulate(int frames);
};
