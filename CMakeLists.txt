cmake_minimum_required(VERSION 3.20)
project(FFMPEG_test LANGUAGES CXX)

set(OUTPUT_SUBDIR ${CMAKE_SYSTEM_PROCESSOR}) # 這會得到 aarch64 或 x86_64
message(STATUS "Target System Processor: ${CMAKE_SYSTEM_PROCESSOR}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")

# 設定輸出目錄
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/${OUTPUT_SUBDIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/lib/${OUTPUT_SUBDIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/lib/${OUTPUT_SUBDIR})


# set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-rpath,/usr/local/lib")

# --- Dependencies ---

# 1. OpenCV
find_package(OpenCV REQUIRED)

# 2. FFmpeg (using PkgConfig)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET 
    libavcodec 
    libavformat  
    libswresample 
    libswscale
    libavutil)

find_package(SDL2 REQUIRED)


# 3. External libraries
# spdlog
set(SPDLOG_BUILD_SHARED OFF CACHE BOOL "Build spdlog as a static library")
add_subdirectory(external/spdlog)

# --- Executable ---

set(SOURCE_FILES
    src/main.cpp
    src/logger.cpp
)

add_executable(${PROJECT_NAME} ${SOURCE_FILES})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    spdlog::spdlog
    ${OpenCV_LIBS}
    PkgConfig::FFMPEG
    ${SDL2_LIBRARIES}
)

# # Optional: Copy or create logs directory
# add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
#     COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:${PROJECT_NAME}>/logs
# )
