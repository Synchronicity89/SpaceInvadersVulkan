# Space Invaders Vulkan Compute Demo Environment

This workspace is a minimal low-level Vulkan environment for a GPU-driven Space Invaders style demo:

- Host code in C.
- Compute, vertex, and fragment shaders in GLSL compiled to SPIR-V.
- A GLFW window plus Vulkan swapchain for on-screen rendering.
- No engine dependency.
- Cross-vendor through the Vulkan loader and vendor drivers.

The sample now renders invaders as GPU-driven point sprites. Each frame:

1. A compute shader updates invader positions in a storage buffer.
2. A graphics pipeline reads that same buffer in the vertex shader.
3. A fragment shader draws bright circular invader dots into the swapchain image.

## Prerequisites

Install these in Ubuntu on WSL2:

1. A C toolchain.
2. CMake 3.24 or newer.
3. Vulkan development packages, including `glslc`.
4. Ninja.

The required Ubuntu packages are:

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build pkg-config gdb libvulkan-dev vulkan-tools glslang-tools glslc libglfw3-dev
```

Sanity checks:

```bash
gcc --version
cmake --version
glslc --version
vulkaninfo --summary
```

## Build

```bash
cmake --preset default
cmake --build --preset debug
```

## Run

```bash
./build/debug/space_invaders_demo
```

For a short non-interactive smoke test:

```bash
./build/debug/space_invaders_demo --frames 120
```

Expected output:

- Vulkan instance creation succeeds.
- A graphics-and-compute capable GPU is selected.
- A window opens and presents animated invader point sprites.
- In `--frames` mode, the app exits automatically after the requested number of frames.

## Workspace Layout

- `src/main.c`: Vulkan host-side setup and compute dispatch.
- `shaders/invaders.comp`: GPU update kernel.
- `shaders/invaders.vert`: Graphics shader that reads invaders from the storage buffer.
- `shaders/invaders.frag`: Point-sprite fragment shader.
- `.vscode/tasks.json`: Configure, build, and run tasks.
- `.vscode/launch.json`: Debug launch for the demo.

## WSL Notes

- Open the folder through the Remote - WSL extension so tasks and debugging run inside Ubuntu.
- This workspace now assumes a Linux shell and Linux paths.
- If `vulkaninfo --summary` reports no usable Vulkan device inside WSL, update your Windows GPU driver and WSL graphics stack before trying to run the demo.
- If the app starts on `llvmpipe`, it will still render, but it is using software Vulkan rather than the physical GPU.

## Next Steps

1. Split state into multiple storage buffers for invaders, bullets, and collisions.
2. Replace point sprites with instanced textured quads.
3. Add staging buffers and device-local VRAM for larger simulation data sets.
