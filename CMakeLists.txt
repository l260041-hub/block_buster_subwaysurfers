cmake_minimum_required(VERSION 3.16)
project(BlockBuster LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SFML 3 REQUIRED COMPONENTS Graphics Audio Window System)

add_executable(BlockBuster main.cpp)
target_link_libraries(BlockBuster PRIVATE SFML::Graphics SFML::Audio SFML::Window SFML::System)

# Copy assets (font, audio, level.txt) next to the exe after each build
add_custom_command(TARGET BlockBuster POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:BlockBuster>/assets)