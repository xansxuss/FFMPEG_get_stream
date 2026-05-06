# FFMPEG_test

A C++ project for testing FFmpeg video decoding with hardware acceleration (CUDA) and displaying results using OpenCV.

## Features

- **RTSP Streaming:** Supports reading video streams from RTSP URLs.
- **Hardware Acceleration:** Utilizes NVIDIA CUDA for high-performance video decoding.
- **Automatic Fallback:** Gracefully falls back to software decoding if hardware acceleration is unavailable.
- **OpenCV Integration:** Decoded frames are converted and displayed using OpenCV's `imshow`.
- **Custom Logging:** Includes a robust logging system powered by `spdlog` with custom formatters for OpenCV types (`cv::Mat`, `cv::Rect`, etc.).
- **Cross-Platform Support:** Configured for both `x86_64` and `aarch64` (ARM) architectures.

## Prerequisites

Ensure you have the following installed on your system:

- **CMake** (version 3.20 or higher)
- **FFmpeg** libraries (libavcodec, libavformat, libswresample, libswscale, libavutil)
- **OpenCV**
- **SDL2**
- **NVIDIA Driver & CUDA Toolkit** (for hardware acceleration)
- **PkgConfig**

## Project Structure

```text
FFMPEG_test/
├── CMakeLists.txt      # Build configuration
├── include/            # Header files
│   └── logger.h
├── src/                # Source files
│   ├── main.cpp        # Main entry point and decoding logic
│   └── logger.cpp      # Logging implementation
├── external/           # External submodules (spdlog, yaml-cpp)
├── lib/                # Architecture-specific static libraries
└── bin/                # Compiled executables output
```

## Getting Started

### 1. Clone the Repository

```bash
git clone --recursive <repository-url>
cd FFMPEG_test
```

### 2. Build the Project

#### Local Build (x86_64)

```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
```

#### Cross-Compilation (aarch64)

If you have a toolchain file, you can use it for cross-compilation:

```bash
mkdir build_arm && cd build_arm
cmake -DCMAKE_TOOLCHAIN_FILE=/path/to/toolchain-aarch64.cmake ..
make -j$(nproc)
```

### 3. Run the Application

The executable will be located in the `bin/` directory under the respective architecture folder.

```bash
./bin/x86_64/FFMPEG_test
```

*Note: You may need to modify the `rtsp_url` in `src/main.cpp` to point to your video source before compiling.*

## Configuration

The application currently uses hardcoded RTSP settings in `src/main.cpp`:

- **RTSP URL:** `rtsp://192.168.33.76:8554/test`
- **Transport:** TCP (for stability)
- **Timeout:** 5 seconds

## Logging

Logs are output to the console and can be configured via the `customLogger` class. The project includes custom `fmt` formatters for common OpenCV types to simplify debugging.

## License

[Insert License Information Here]
