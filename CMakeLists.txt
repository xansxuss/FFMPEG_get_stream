cmake_minimum_required(VERSION 3.20)
project(FFMPEG_test LANGUAGES CXX)

set(OUTPUT_SUBDIR ${CMAKE_SYSTEM_PROCESSOR}) # 這會得到 aarch64 或 x86_64
message(STATUS "Target System Processor: ${CMAKE_SYSTEM_PROCESSOR}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")

set(CMAKE_CUDA_STANDARD 17)
enable_language(CUDA)
set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} -Xptxas=-v")

# 設定輸出目錄
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/${OUTPUT_SUBDIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/lib/${OUTPUT_SUBDIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/lib/${OUTPUT_SUBDIR})


# set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-rpath,/usr/local/lib")

# --- Dependencies ---




# FFmpeg (using PkgConfig)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET 
    libavcodec 
    libavformat  
    libswresample 
    libswscale
    libavutil)
# OpenCV
find_package(OpenCV REQUIRED)
# SDL2
find_package(SDL2 REQUIRED)
# cuda
find_package(CUDAToolkit REQUIRED)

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
    ${CUDAToolkit_INCLUDE_DIRS}
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    spdlog::spdlog
    ${OpenCV_LIBS}
    PkgConfig::FFMPEG
    ${SDL2_LIBRARIES}
    CUDA::cudart
    CUDA::nppc           # NPP 核心 (必需)
    CUDA::nppig          # NPP Image Geometry (縮放、旋轉等，最常用)
    CUDA::nppim   # Image Morphological (包含 nppiMalloc 等記憶體分配)
    CUDA::nppicc         # NPP Color Conversion (色彩空間轉換)
    CUDA::nppif          # NPP Image Filtering
    CUDA::nppisu 

)

# # Optional: Copy or create logs directory
# add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
#     COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:${PROJECT_NAME}>/logs
# )
