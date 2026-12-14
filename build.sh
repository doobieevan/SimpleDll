#!/bin/bash
set -e

echo "========================================="
echo "  ModMenu Build Script"
echo "========================================="
echo ""

# Check for MinHook
if [ ! -f "lib/MinHook.lib" ]; then
    echo "MinHook not found. Building..."
    mkdir -p lib
    git clone --depth 1 https://github.com/usagi/minhook.git MinHook
    cd MinHook
    mkdir build && cd build
    cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
    cmake --build . --config Release
    cp MinHook.dll ../lib/
    cp lib/MinHook.a ../lib/
    cd ../../
fi

# Create build directory
mkdir -p build
cd build

# Configure
echo "Configuring..."
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release

# Build
echo "Building..."
cmake --build . --config Release

echo ""
echo "========================================="
echo "  Build Complete!"
echo "========================================="
echo "Output: $(pwd)/ModMenu.exe"
echo "GameHook DLL: $(pwd)/../GameHook.dll"
echo ""
echo "Usage:"
echo "  1. Put GameHook.dll in the game directory"
echo "  2. Run ModMenu.exe"
echo "  3. Select a game and click Inject"
echo "  4. Press injection key (CTRL+I) to trigger"
echo ""
