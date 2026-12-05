# ============================================================================
# src — the three libraries and every executable, each from its own CMakeLists
# ============================================================================
# Recursive, per-module layout: the engine, the window library and the CLI
# library are built first, then the two executable groups consume them. Order
# matters only for readability (target_link_libraries resolves by name); CMake
# sequences the actual build via the module import graph + link dependencies.
add_subdirectory(gldx)
add_subdirectory(gldxwin)
add_subdirectory(gldxcli)

# The applications only call GLFW (shared) and GLAD (static, loads GL at
# runtime), so no direct OpenGL / X11 / Cocoa linking is required here — those
# dependencies are carried transitively by the GLFW and GLAD targets, which the
# gldx library links PUBLIC. Each executable is a sole consumer of the imports.
#
#   GLFW_Template  the third-person Island Roam application (main.cpp + game/).
#                  The original hand-assembled hello-triangle remains available
#                  in demo/hello_triangle.
#   demo/*         the feature demos, one executable each, collected by the
#                  nested add_subdirectory (see demo/CMakeLists.txt).
#
# The primary target keeps its historic name so the CI artifact
# GLFW_Template-<platform> is unaffected. It is defined here rather than under
# demo/ so the application entry stays with the sources. TARGET_NAME is set in
# the root CMakeLists.
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS
     ${CMAKE_CURRENT_SOURCE_DIR}/game/*.cpp)

add_executable(${TARGET_NAME} main.cpp ${GAME_SOURCES})

target_include_directories(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(${TARGET_NAME} PRIVATE gldxwin gldxcli gldx)

set_target_properties(${TARGET_NAME} PROPERTIES
    OUTPUT_NAME ${APP_OUTPUT_NAME}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})

# Runtime assets are staged only when packaging, not after every recompile.
# 'cmake --build build --target stage_game' or the CI install step creates one
# relocatable directory containing the executable and all resources it needs.
if(GLDX_BUNDLE_ASSETS)
    install(TARGETS ${TARGET_NAME} RUNTIME DESTINATION .)
    install(DIRECTORY ${CMAKE_SOURCE_DIR}/src/assets/ DESTINATION src/assets)
    install(DIRECTORY ${CMAKE_SOURCE_DIR}/assets/ DESTINATION assets)

    add_custom_target(stage_game
        COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR}
                --config $<CONFIG> --prefix ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
        COMMENT "Stage IslandRoam executable and runtime assets")
endif()

# MSVC: /bigobj for the same reason every demo target carries it (see
# src/demo/CMakeLists.txt) - this TU imports three modules. It is NOT a C1605 /
# C2011 fix; what fixes those is the module-environment rule in
# src/gldx/CMakeLists.txt (/utf-8 exported PUBLIC, inherited here through
# target_link_libraries) plus the include-before-import ordering rule.
if(CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
    target_compile_options(${TARGET_NAME} PRIVATE /bigobj)
endif()

if(GLDX_BUILD_DEMOS)
    add_subdirectory(demo)
endif()
