cmake_minimum_required(VERSION 3.16)

project(OTRZero VERSION 1.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE BOOL "Export compile_commands.json" FORCE)

option(OTR_USE_LVGL "Build the CardputerZero LVGL device skeleton" OFF)
option(OTR_USE_SDL "Use SDL for LVGL desktop testing when OTR_USE_LVGL is enabled" ON)

file(GLOB_RECURSE OTRZERO_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

if(NOT OTR_USE_LVGL)
    list(FILTER OTRZERO_SOURCES EXCLUDE REGEX ".*/src/device/.*")
endif()

find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

add_executable(${PROJECT_NAME}
    ${OTRZERO_SOURCES}
)

target_include_directories(${PROJECT_NAME}
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party"
)

target_compile_definitions(${PROJECT_NAME}
    PRIVATE
        OTR_USE_LVGL=$<BOOL:${OTR_USE_LVGL}>
        OTR_USE_SDL=$<BOOL:${OTR_USE_SDL}>
        LV_USE_SDL=$<BOOL:${OTR_USE_SDL}>
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        CURL::libcurl
        Threads::Threads
)

if(OTR_USE_LVGL)
    include(FetchContent)
    if(OTR_USE_SDL)
        find_package(SDL2 REQUIRED)
    endif()

    # Match the CardputerZero example setup and keep the fetched LVGL build
    # lean: avoid the ARM Helium assembly path and skip demos/examples.
    set(LV_USE_OS "NONE" CACHE STRING "" FORCE)
    set(LV_USE_DRAW_SW_ASM 0 CACHE BOOL "" FORCE)
    set(LV_USE_NEMA_GFX 0 CACHE BOOL "" FORCE)
    set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
    set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
    set(LV_CONF_BUILD_DISABLE_THORVG_INTERNAL ON CACHE BOOL "" FORCE)

    FetchContent_Declare(
        lvgl
        GIT_REPOSITORY https://github.com/lvgl/lvgl.git
        GIT_TAG v9.2.2
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(lvgl)

    get_target_property(_lvgl_src lvgl SOURCES)
    if(_lvgl_src)
        list(FILTER _lvgl_src EXCLUDE REGEX "\\.S$")
        set_target_properties(lvgl PROPERTIES SOURCES "${_lvgl_src}")
    endif()

    target_compile_definitions(lvgl PUBLIC
        LV_CONF_INCLUDE_SIMPLE=1
        LV_USE_LINUX_FBDEV=1
        LV_USE_EVDEV=1
        LV_USE_SDL=$<BOOL:${OTR_USE_SDL}>
    )
    target_include_directories(lvgl PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_include_directories(${PROJECT_NAME}
        PRIVATE
            "${lvgl_SOURCE_DIR}"
    )

    set(_otr_lvgl_link_libs lvgl)
    if(TARGET lvgl_linux)
        list(APPEND _otr_lvgl_link_libs lvgl_linux)
    endif()
    if(TARGET lvgl::lvgl_drivers)
        list(APPEND _otr_lvgl_link_libs lvgl::lvgl_drivers)
    endif()
    if(OTR_USE_SDL)
        if(TARGET SDL2::SDL2)
            list(APPEND _otr_lvgl_link_libs SDL2::SDL2)
        else()
            list(APPEND _otr_lvgl_link_libs ${SDL2_LIBRARIES})
        endif()
    endif()

    target_link_libraries(${PROJECT_NAME}
        PRIVATE
            ${_otr_lvgl_link_libs}
            m
            pthread
    )
endif()

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic)
endif()
