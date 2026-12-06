cmake_minimum_required(VERSION 3.16)
project(psp_apple_music_local C)

set(CMAKE_C_STANDARD 11)

option(FETCH_SINGLE_HEADERS "Download dr_libs and stb headers via CMake" OFF)
if(FETCH_SINGLE_HEADERS)
    include(FetchContent)
    FetchContent_Declare(dr_libs GIT_REPOSITORY https://github.com/mackron/dr_libs.git GIT_TAG master)
    FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG master)
    FetchContent_MakeAvailable(dr_libs stb)
    include_directories(${dr_libs_SOURCE_DIR} ${stb_SOURCE_DIR})
endif()

add_executable(${PROJECT_NAME}
    src/main.c
    src/ui_apple.c
    src/audio_engine.c
    src/metadata_art.c
    src/lyrics.c
)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    pspgu
    pspgum
    pspaudio
    pspctrl
    pspdisplay
    psppower
    m
)

create_pbp_file(
    TARGET ${PROJECT_NAME}
    TITLE "Apple Music Local (PSP)"
)
