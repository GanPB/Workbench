cmake_minimum_required(VERSION 3.21)
project(Workbench VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGL OpenGLWidgets)
find_package(OpenGL REQUIRED)
find_package(glm QUIET)

set(WORKBENCH_SOURCES
    src/main.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/render/Camera.h
    src/render/Camera.cpp
    src/render/Grid.h
    src/render/Grid.cpp
    src/render/Viewport.h
    src/render/Viewport.cpp
)

qt_add_executable(workbench ${WORKBENCH_SOURCES})

target_include_directories(workbench PRIVATE src)
target_compile_definitions(workbench PRIVATE WORKBENCH_VERSION="${PROJECT_VERSION}")

target_link_libraries(workbench PRIVATE
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    OpenGL::GL
)

if (glm_FOUND)
    target_link_libraries(workbench PRIVATE glm::glm)
else()
    find_path(GLM_INCLUDE_DIR glm/glm.hpp REQUIRED)
    target_include_directories(workbench PRIVATE ${GLM_INCLUDE_DIR})
endif()

# ---------------------------------------------------------------------------
# Headless render check. Draws the viewport's grid into an offscreen
# framebuffer and asserts the result, so the renderer can be verified on a
# machine with no display server.
# ---------------------------------------------------------------------------
include(CTest)
if (BUILD_TESTING)
    add_executable(render_smoke
        tests/render_smoke.cpp
        src/render/Camera.h
        src/render/Camera.cpp
        src/render/Grid.h
        src/render/Grid.cpp
    )
    target_include_directories(render_smoke PRIVATE src)
    target_link_libraries(render_smoke PRIVATE Qt6::Gui Qt6::OpenGL OpenGL::GL)

    if (glm_FOUND)
        target_link_libraries(render_smoke PRIVATE glm::glm)
    else()
        target_include_directories(render_smoke PRIVATE ${GLM_INCLUDE_DIR})
    endif()

    add_test(NAME render_smoke COMMAND render_smoke)
    set_tests_properties(render_smoke PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
endif()
