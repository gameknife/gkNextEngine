#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Vulkan/WindowSurface.hpp"

#include <SDL3/SDL_video.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UIKit/UIKit.h>

namespace Vulkan
{
    void Window::ApplyDrawableSizeLimit() const
    {
        if (config_.MaxDrawableHeight == 0 || window_ == nullptr)
        {
            return;
        }

        const SDL_PropertiesID properties = SDL_GetWindowProperties(window_);
        UIWindow* window = (__bridge UIWindow*)SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
        // SDL attaches the Vulkan Metal view to its root controller even while the window is hidden.
        UIView* metalView = window.rootViewController.view;
        if (![metalView.layer isKindOfClass:[CAMetalLayer class]] || metalView.bounds.size.height <= 0.0)
        {
            SPDLOG_WARN("Unable to apply the iOS drawable size limit to the SDL Metal view");
            return;
        }

        const VkExtent2D extent = FramebufferSize();
        CAMetalLayer* layer = (CAMetalLayer*)metalView.layer;
        // SDL uses contentsScale when UIKit lays out the Metal view again.
        layer.contentsScale = static_cast<CGFloat>(extent.height) / metalView.bounds.size.height;
        layer.drawableSize = CGSizeMake(extent.width, extent.height);
    }
}
