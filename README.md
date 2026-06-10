# Space Invaders Vulkan Compute Demo Environment

This workspace is a low-level Vulkan environment for a GPU-driven Space Invaders style demo:

- Host code in C.
- Compute, vertex, and fragment shaders in GLSL compiled to SPIR-V.
- A GLFW window plus Vulkan swapchain for on-screen rendering.
- No engine dependency.
- Cross-vendor through the Vulkan loader and vendor drivers.

The sample now renders textured invader, bullet, and player quads. Each frame:

1. A compute shader updates player state, friendly and enemy bullets, collisions, score, lives, and invaders in GPU storage buffers.
2. Graphics draws instanced quads that read entity state directly from those buffers.
3. A sampled sprite atlas stored in device-local image memory gives the entities a retro sprite look.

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

Controls:

- `A` or Left Arrow: move left.
- `D` or Right Arrow: move right.
- `Space`: fire bullets.

Gameplay:

- The player ship now renders from the bottom of the screen.
- Invaders can fire back.
- Score and remaining lives are shown in the window title.
- When lives reach zero or invaders reach the player line, the game enters a short game-over flow.

For a short non-interactive smoke test:

```bash
./build/debug/space_invaders_demo --frames 120
```

Expected output:

- Vulkan instance creation succeeds.
- A graphics-and-compute capable GPU is selected.
- A window opens and presents animated textured invaders, bullets, and the player ship from a bottom-up perspective.
- In `--frames` mode, the app exits automatically after the requested number of frames.

## Workspace Layout

- `src/main.c`: Vulkan host-side setup, staged uploads, compute simulation, and graphics rendering.
- `shaders/invaders.comp`: GPU update kernel.
- `shaders/invaders.vert`: Instanced quad vertex shader that reads GPU entity buffers.
- `shaders/invaders.frag`: Sampled sprite fragment shader.
- `.vscode/tasks.json`: Configure, build, and run tasks.
- `.vscode/launch.json`: Debug launch for the demo.

## WSL Notes

- Open the folder through the Remote - WSL extension so tasks and debugging run inside Ubuntu.
- This workspace now assumes a Linux shell and Linux paths.
- If `vulkaninfo --summary` reports no usable Vulkan device inside WSL, update your Windows GPU driver and WSL graphics stack before trying to run the demo.
- If the app starts on `llvmpipe`, it will still render, but it is using software Vulkan rather than the physical GPU.

## Next Steps

1. Add distinct enemy projectile sprites or color variants.
2. Move more simulation state into compact GPU-side structs or packed bitfields.
3. Add audio and a proper victory state when all invaders are cleared.
