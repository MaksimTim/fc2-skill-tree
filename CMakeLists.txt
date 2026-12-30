cmake_minimum_required(VERSION 3.20)
project(SkillTree CXX RC)

if (NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Far Cry 2 is a 32-bit game: configure an x86 build")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/WX> $<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
add_compile_definitions(NOMINMAX)

# How the skill screen looks.
set(LOOK src/gamefiles.cpp src/art.cpp src/paint.cpp src/notebook.cpp src/panel.cpp src/resources.rc)

add_library(skilltree SHARED src/main.cpp src/engine.cpp src/progress.cpp src/attribution.cpp
  src/skills.cpp src/words.cpp src/feed.cpp src/tally.cpp src/health.cpp src/body.cpp src/alarm.cpp src/orders.cpp ${LOOK} src/gamma.cpp src/overlay.cpp src/input.cpp src/sound.cpp src/screen.cpp)
target_include_directories(skilltree PRIVATE src third_party/fcse)
target_link_libraries(skilltree PRIVATE gdiplus user32 dxguid)

enable_testing()
add_executable(skilltree_tests tests/tests.cpp src/progress.cpp src/attribution.cpp src/skills.cpp src/words.cpp src/feed.cpp src/gamma.cpp src/gamefiles.cpp)
target_include_directories(skilltree_tests PRIVATE src)
add_test(NAME skilltree_tests COMMAND skilltree_tests)

# Draws the screen with a real Direct3D 9 device, checks it, and saves it as PNG files to look at.
add_executable(skilltree_preview tests/preview.cpp src/progress.cpp src/skills.cpp src/words.cpp src/feed.cpp ${LOOK} src/gamma.cpp src/overlay.cpp)
target_include_directories(skilltree_preview PRIVATE src)
target_link_libraries(skilltree_preview PRIVATE gdiplus user32 d3d9)
# The notebook look is made of the game's own textures: without a copy of the game only the classic one is checked.
set(FARCRY2_DATA "${CMAKE_SOURCE_DIR}/../../Far Cry 2/Data_Win32" CACHE PATH "Data_Win32 of an installed Far Cry 2")
add_test(NAME skilltree_preview COMMAND skilltree_preview ${FARCRY2_DATA})
