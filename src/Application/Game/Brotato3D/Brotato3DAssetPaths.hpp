#pragma once

#include "Engine/Common/CoreMinimal.hpp"

namespace Brotato3D::Assets
{
    inline std::string Sfx(const std::string& relPath)
    {
        return "assets/projects/Brotato3D/Content/audio/" + relPath;
    }

    inline std::string Icon(const std::string& category, const std::string& id)
    {
        return "assets/projects/Brotato3D/Content/icons/" + category + "/" + id + ".png";
    }
}
