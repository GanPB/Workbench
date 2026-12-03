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

function(workbench_warnings target)
    if (MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
    endif()
endfunction()

set(WORKBENCH_KERNEL_SOURCES
    src/kernel/types.h
    src/kernel/mesh.h
    src/kernel/mesh.cpp
    src/kernel/shapes.h
    src/kernel/shapes.cpp
    src/kernel/triangulate.h
    src/kernel/triangulate.cpp
)

# Document, inference and tools: no Qt, no GL. Linked into the app and tested
# on their own.
set(WORKBENCH_MODEL_SOURCES
    src/units/units.h
    src/units/units.cpp
    src/model/document.h
    src/model/document.cpp
    src/infer/infer.h
    src/infer/infer.cpp
    src/tools/tools.h
    src/tools/tools.cpp
    src/io/document_io.h
    src/io/document_io.cpp
)

set(WORKBENCH_SOURCES
    src/main.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/StartWindow.h
    src/ui/StartWindow.cpp
    src/ui/ProjectLibrary.h
    src/ui/ProjectLibrary.cpp
    src/ui/PropertiesPanel.h
    src/ui/PropertiesPanel.cpp
    src/ui/CollectionsPanel.h
    src/ui/CollectionsPanel.cpp
    src/ui/PreferencesDialog.h
    src/ui/PreferencesDialog.cpp
    src/ui/Language.h
    src/ui/Language.cpp
    src/ui/SpanishText.cpp
    src/ui/AppStyle.h
    src/ui/AppStyle.cpp
    src/render/Camera.h
    src/render/Camera.cpp
    src/render/Grid.h
    src/render/Grid.cpp
    src/render/MeshRenderer.h
    src/render/MeshRenderer.cpp
    src/render/Viewport.h
    src/render/Viewport.cpp
    ${WORKBENCH_KERNEL_SOURCES}
    ${WORKBENCH_MODEL_SOURCES}
)

qt_add_executable(workbench ${WORKBENCH_SOURCES})
workbench_warnings(workbench)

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
        src/render/MeshRenderer.h
        src/render/MeshRenderer.cpp
        ${WORKBENCH_KERNEL_SOURCES}
        ${WORKBENCH_MODEL_SOURCES}
    )
    target_include_directories(render_smoke PRIVATE src)
    target_link_libraries(render_smoke PRIVATE Qt6::Gui Qt6::OpenGL OpenGL::GL)
    workbench_warnings(render_smoke)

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

    # Camera maths needs no window and no GL context at all.
    add_executable(camera_test
        tests/camera_test.cpp
        src/render/Camera.h
        src/render/Camera.cpp
    )
    target_include_directories(camera_test PRIVATE src)
    workbench_warnings(camera_test)

    if (glm_FOUND)
        target_link_libraries(camera_test PRIVATE glm::glm)
    else()
        target_include_directories(camera_test PRIVATE ${GLM_INCLUDE_DIR})
    endif()

    add_test(NAME camera_test COMMAND camera_test)

    # Geometry kernel: no Qt, no GL, no window.
    add_executable(kernel_test
        tests/kernel_test.cpp
        ${WORKBENCH_KERNEL_SOURCES}
    )
    target_include_directories(kernel_test PRIVATE src)
    workbench_warnings(kernel_test)

    if (glm_FOUND)
        target_link_libraries(kernel_test PRIVATE glm::glm)
    else()
        target_include_directories(kernel_test PRIVATE ${GLM_INCLUDE_DIR})
    endif()

    add_test(NAME kernel_test COMMAND kernel_test)

    # Drawing tools and inference: state machines and snapping, still no window.
    add_executable(tools_test
        tests/tools_test.cpp
        src/render/Camera.h
        src/render/Camera.cpp
        ${WORKBENCH_KERNEL_SOURCES}
        ${WORKBENCH_MODEL_SOURCES}
    )
    target_include_directories(tools_test PRIVATE src)
    workbench_warnings(tools_test)

    if (glm_FOUND)
        target_link_libraries(tools_test PRIVATE glm::glm)
    else()
        target_include_directories(tools_test PRIVATE ${GLM_INCLUDE_DIR})
    endif()

    add_test(NAME tools_test COMMAND tools_test)

    # Document save/load: plain text in, plain text out, no Qt or GL.
    add_executable(io_test
        tests/io_test.cpp
        src/render/Camera.h
        src/render/Camera.cpp
        ${WORKBENCH_KERNEL_SOURCES}
        ${WORKBENCH_MODEL_SOURCES}
    )
    target_include_directories(io_test PRIVATE src)
    workbench_warnings(io_test)

    if (glm_FOUND)
        target_link_libraries(io_test PRIVATE glm::glm)
    else()
        target_include_directories(io_test PRIVATE ${GLM_INCLUDE_DIR})
    endif()

    add_test(NAME io_test COMMAND io_test)

    # The interface language: a table lookup, Qt's core only, no window.
    add_executable(language_test
        tests/language_test.cpp
        src/ui/Language.h
        src/ui/Language.cpp
        src/ui/SpanishText.cpp
    )
    target_include_directories(language_test PRIVATE src)
    target_link_libraries(language_test PRIVATE Qt6::Core)
    workbench_warnings(language_test)

    add_test(NAME language_test COMMAND language_test)

    # Unit parsing and formatting: pure string/number work.
    add_executable(units_test
        tests/units_test.cpp
        src/units/units.h
        src/units/units.cpp
    )
    target_include_directories(units_test PRIVATE src)
    workbench_warnings(units_test)

    add_test(NAME units_test COMMAND units_test)
endif()
