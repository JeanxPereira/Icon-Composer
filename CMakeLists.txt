cmake_minimum_required(VERSION 3.28)

project(IconComposer VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(WIN32)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

# The build tree's place, under the person's own folder, stays out of the program.
add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:-ffile-prefix-map=${CMAKE_BINARY_DIR}/=>")

# Glassier, the interface's library: its source tree beside this one unless GLASSIER_DIR names another.
set(GLASSIER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Glassier" CACHE PATH "Glassier's source tree")
if(NOT EXISTS "${GLASSIER_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Glassier was not found at ${GLASSIER_DIR}: set GLASSIER_DIR to its source tree.")
endif()
add_subdirectory("${GLASSIER_DIR}" Glassier EXCLUDE_FROM_ALL)

# The renderer of before, for Source/Drawing alone.
add_subdirectory(Previous/Source/IconComposerFoundation EXCLUDE_FROM_ALL)
add_subdirectory(Previous/Source/CoreSVG EXCLUDE_FROM_ALL)
add_subdirectory(Previous/Source/RenderBox EXCLUDE_FROM_ALL)
if(WIN32)
    # Its half floats (_Float16) are converted by the compiler's own library, which Clang does not link here by itself.
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-resource-dir OUTPUT_VARIABLE CLANG_RESOURCES OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    file(TO_CMAKE_PATH "${CLANG_RESOURCES}" CLANG_RESOURCES)
    target_link_libraries(RenderBox PUBLIC "${CLANG_RESOURCES}/lib/windows/clang_rt.builtins-x86_64.lib")
endif()

# The .icon document: no window, no graphics card.
add_library(IconDocument STATIC
    Source/Document/History.cpp
    Source/Document/IconDocument.cpp
    Source/Document/Json.cpp
    Source/Document/Values.cpp)
target_include_directories(IconDocument PUBLIC Source)
glassier_target_warnings(IconDocument)

add_library(IconDrawing STATIC Source/Drawing/IconPicture.cpp Source/Drawing/Outline.cpp)
target_link_libraries(IconDrawing PUBLIC IconDocument PRIVATE RenderBox)
glassier_target_warnings(IconDrawing)

# The window of a document.
add_library(IconEditor STATIC
    Source/Editor/Backgrounds.cpp
    Source/Editor/CanvasMarks.cpp
    Source/Editor/Colors.cpp
    Source/Editor/Commands.cpp
    Source/Editor/Editor.cpp
    Source/Editor/EditorWindow.cpp
    Source/Editor/Export.cpp
    Source/Editor/FillColors.cpp
    Source/Editor/Geometry.cpp
    Source/Editor/Guides.cpp
    Source/Editor/IconCanvas.cpp
    Source/Editor/Inspector.cpp
    Source/Editor/LayerSidebar.cpp
    Source/Editor/Open.cpp
    Source/Editor/Pictures.cpp
    Source/Editor/PreviewStrip.cpp
    Source/Editor/Program.cpp
    Source/Editor/RenditionBar.cpp
    Source/Editor/Rows.cpp
    Source/Editor/Settings.cpp
    Source/Editor/SizesSheet.cpp
    Source/Editor/Toolbar.cpp)
target_link_libraries(IconEditor PUBLIC IconDrawing GlassierApp)
glassier_target_warnings(IconEditor)

glassier_add_program(IconComposer Source/Main.cpp)
target_link_libraries(IconComposer PRIVATE IconEditor)
# Its icon is Apple's: taken from the assets when Icon/MakeIcon.py has made it there, and never committed.
set(ICON_COMPOSER_ICON "${GLASSIER_DIR}/Assets/Applications/Icon Composer.app/Contents/Resources/AppIcon.ico")
if(WIN32 AND EXISTS "${ICON_COMPOSER_ICON}")
    enable_language(RC)
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/IconComposer.rc" CONTENT "1 ICON \"@ICON_COMPOSER_ICON@\"\n" @ONLY)
    target_sources(IconComposer PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/IconComposer.rc")
endif()

# What looks at it, for the bench: it stays in the build tree.
add_executable(IconComposerCheck Source/Check.cpp)
target_link_libraries(IconComposerCheck PRIVATE IconEditor)
glassier_target_warnings(IconComposerCheck)

# ctest --preset windows-release.
enable_testing()
add_executable(IconComposerTests Tests/TestDocument.cpp)
target_link_libraries(IconComposerTests PRIVATE IconDocument doctest::doctest_with_main)
glassier_target_warnings(IconComposerTests)
# doctest numbers its test cases with __COUNTER__.
target_compile_options(IconComposerTests PRIVATE -Wno-c2y-extensions)
add_test(NAME IconComposerTests COMMAND IconComposerTests)
