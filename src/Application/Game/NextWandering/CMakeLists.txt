file(GLOB_RECURSE nextWanderingSources CONFIGURE_DEPENDS "*.cpp" "*.hpp" "*.h")

gk_add_application(NextWandering
    SOURCES ${nextWanderingSources}
    MODULES
        ${GK_STANDARD_RUNTIME_MODULES}
        ScadLoader
    LINK NextGameplay
)

# Separate entry point for the ground-only vertical slice.
if(NOT IOS)
    gk_add_application(NextWanderingNorth
        SOURCES ${nextWanderingSources}
        MODULES ${GK_STANDARD_RUNTIME_MODULES} ScadLoader
        LINK NextGameplay
        DEFINES NW_NORTH_SAMPLE=1
    )
endif()
