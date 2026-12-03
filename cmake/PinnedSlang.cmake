include_guard(GLOBAL)

# The Slang compiler pinned in gnb.toml [external.slang], apart from the Vulkan SDK's older copy.
# `gnb setup` / `gnb build` install it to external/slang/<version> and record <version> in
# external/slang/.current_version.
#
# Sets outVar to the absolute path of that slangc, or unsets it when no pinned release is installed
# (callers then fall back to the SDK). Unset rather than "": find_program treats a variable that
# holds "" as already found and skips its search. The version file becomes a configure dependency
# of the calling directory, so bumping the pin reconfigures on the next build.
function(gk_find_pinned_slangc outVar repoRoot)
    set(result "")
    set(slangRoot "${repoRoot}/external/slang")
    if(EXISTS "${slangRoot}/.current_version")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${slangRoot}/.current_version")
        file(STRINGS "${slangRoot}/.current_version" version LIMIT_COUNT 1)
        string(STRIP "${version}" version)
        if(CMAKE_HOST_WIN32)
            set(slangcName "slangc.exe")
        else()
            set(slangcName "slangc")
        endif()
        set(candidate "${slangRoot}/${version}/bin/${slangcName}")
        if(version AND EXISTS "${candidate}")
            get_filename_component(result "${candidate}" ABSOLUTE)
        endif()
    endif()
    if(result)
        set(${outVar} "${result}" PARENT_SCOPE)
    else()
        unset(${outVar} PARENT_SCOPE)
    endif()
endfunction()
