cmake_minimum_required(VERSION 3.24)

project(SpaceInvadersVulkan VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(Vulkan REQUIRED)
find_package(glfw3 3.3 REQUIRED)

if(NOT Vulkan_GLSLC_EXECUTABLE)
    message(FATAL_ERROR "The Vulkan shader compiler 'glslc' was not found. Install Vulkan development tools so glslc is available on PATH.")
endif()

set(SHADER_OUTPUT_DIR ${CMAKE_BINARY_DIR}/shaders)
set(SHADER_SOURCES
    shaders/invaders.comp
    shaders/invaders.vert
    shaders/invaders.frag
)
set(SHADER_BINARIES)

foreach(SHADER_SOURCE IN LISTS SHADER_SOURCES)
    get_filename_component(SHADER_NAME ${SHADER_SOURCE} NAME)
    set(SHADER_INPUT ${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_SOURCE})
    set(SHADER_OUTPUT ${SHADER_OUTPUT_DIR}/${SHADER_NAME}.spv)

    add_custom_command(
        OUTPUT ${SHADER_OUTPUT}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUTPUT_DIR}
        COMMAND ${Vulkan_GLSLC_EXECUTABLE} ${SHADER_INPUT} -o ${SHADER_OUTPUT}
        DEPENDS ${SHADER_INPUT}
        COMMENT "Compiling ${SHADER_NAME} to SPIR-V"
        VERBATIM
    )

    list(APPEND SHADER_BINARIES ${SHADER_OUTPUT})
endforeach()

add_custom_target(space_invaders_shaders ALL DEPENDS ${SHADER_BINARIES})

add_executable(space_invaders_demo
    src/main.c
)

add_dependencies(space_invaders_demo space_invaders_shaders)

target_compile_definitions(space_invaders_demo PRIVATE
    PROJECT_COMPUTE_SHADER_PATH="${SHADER_OUTPUT_DIR}/invaders.comp.spv"
    PROJECT_VERTEX_SHADER_PATH="${SHADER_OUTPUT_DIR}/invaders.vert.spv"
    PROJECT_FRAGMENT_SHADER_PATH="${SHADER_OUTPUT_DIR}/invaders.frag.spv"
)
target_link_libraries(space_invaders_demo PRIVATE Vulkan::Vulkan glfw)

if(MSVC)
    target_compile_options(space_invaders_demo PRIVATE /W4 /permissive-)
else()
    target_compile_options(space_invaders_demo PRIVATE -Wall -Wextra -Wpedantic)
endif()
