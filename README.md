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
5. `ffmpeg` if you want direct MP4 recording.

The required Ubuntu packages are:

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build pkg-config gdb libvulkan-dev vulkan-tools glslang-tools glslc libglfw3-dev ffmpeg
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

For offline frame capture to a directory of PPM images:

```bash
./build/debug/space_invaders_demo --frames 120 --capture-dir capture_frames
```

For direct MP4 recording through `ffmpeg`:

```bash
./build/debug/space_invaders_demo --frames 120 --record out.mp4
```

To override the recording frame rate:

```bash
./build/debug/space_invaders_demo --frames 120 --record out.mp4 --record-fps 30
```

You can convert the captured frames into a video with `ffmpeg`:

```bash
ffmpeg -y -framerate 60 -i capture_frames/frame_%06d.ppm -c:v libx264 -pix_fmt yuv420p out.mp4
```

Expected output:

- Vulkan instance creation succeeds.
- A graphics-and-compute capable GPU is selected.
- A window opens and presents animated textured invaders, bullets, and the player ship from a bottom-up perspective.
- In `--frames` mode, the app exits automatically after the requested number of frames.
- In `--capture-dir` mode, the app writes one PPM image per rendered frame into the target directory.
- In `--record` mode, the app streams rendered frames to `ffmpeg` and writes an MP4 file.
- `--record-fps` controls the output video frame rate for `--record` mode and defaults to 60.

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

### Picking a WSL distro

- Prefer a supported Ubuntu LTS distro for graphics work in WSL, and keep your main distro separate from experiments.
- If your current distro only reports `llvmpipe`, install a second WSL distro and test there before changing your primary environment.
- A good baseline is: current Windows GPU drivers, current WSL/WSLg, and an Ubuntu release with actively maintained Mesa packages.

To list available distros and install a second Ubuntu instance:

```powershell
wsl --list --online
wsl --install Ubuntu-24.04 --no-launch
```

Then enter that distro directly:

```powershell
wsl -d Ubuntu-24.04
```

### Base packages

Install the normal build and Vulkan tools first:

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build pkg-config gdb libvulkan-dev vulkan-tools glslang-tools glslc libglfw3-dev mesa-utils
```

### Determine whether WSL is using a real GPU

Start with the Vulkan and OpenGL summaries:

```bash
vulkaninfo --summary
glxinfo -B
```

What you want to see:

- A physical GPU in `vulkaninfo --summary`, not `PHYSICAL_DEVICE_TYPE_CPU`.
- A hardware renderer in `glxinfo -B`, not `llvmpipe`.
- The demo printing a hardware GPU name at startup.

Signs that WSL is still on software rendering:

- `deviceName = llvmpipe` in `vulkaninfo --summary`.
- `Accelerated: no` in `glxinfo -B`.
- The demo prints `Using GPU: llvmpipe ...`.

### Update Mesa when Vulkan falls back to llvmpipe

Some distro package sets ship OpenGL-on-D3D12 support before they ship the Vulkan-on-D3D12 backend needed by this demo. If `vulkaninfo --summary` still picks `llvmpipe`, update Mesa from a maintained Mesa package source for your distro and then retest.

One common example on Ubuntu is the Kisak Mesa PPA:

```bash
sudo apt-get install -y software-properties-common
sudo add-apt-repository -y ppa:kisak/kisak-mesa
sudo apt-get update
sudo apt-get install -y mesa-vulkan-drivers mesa-utils libgl1-mesa-dri libegl-mesa0 libglx-mesa0 mesa-libgallium
```

After the Mesa update, verify that the Vulkan D3D12 backend exists:

```bash
find /usr -iname '*dzn*'
ls /usr/share/vulkan/icd.d
```

A working setup should usually include:

- `libvulkan_dzn.so`
- `dzn_icd.json`

### Verify which GPU Vulkan will actually use

If `dzn` is present, force the loader to use it and inspect the reported device:

```bash
VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/dzn_icd.json vulkaninfo --summary
```

Then run the demo through that same ICD:

```bash
VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/dzn_icd.json ./build/debug/space_invaders_demo --frames 120
```

You want the demo to print a hardware-backed device name such as:

```text
Using GPU: Microsoft Direct3D12 (NVIDIA GeForce RTX 2060)
```

If it still prints `llvmpipe`, Vulkan is still on the software path.

### Choosing the best GPU for the demo

- Prefer the discrete GPU if WSL exposes it correctly and the demo starts on that adapter.
- The simplest test is the demo's startup log: it tells you which GPU Vulkan selected.
- On multi-GPU systems, OpenGL and Vulkan may not pick the same adapter, so always trust the Vulkan result for this project.
- If you need to compare adapters, rerun `vulkaninfo --summary` and the demo after any environment change rather than assuming the same GPU stayed active.

If Mesa supports adapter-name selection on your system, you can try steering the D3D12 backend before launching the demo:

```bash
MESA_D3D12_DEFAULT_ADAPTER_NAME='NVIDIA' VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/dzn_icd.json ./build/debug/space_invaders_demo
```

If adapter-name selection has no effect, rely on the GPU that `vulkaninfo --summary` and the demo actually report.

### Open the repo in the tested distro

Once you have a distro and Mesa configuration that selects the right Vulkan device, open VS Code through that distro:

```powershell
wsl -d Ubuntu-24.04 bash -lc "cd /mnt/c/Users/$env:USERNAME/source/repos/SpaceInvadersVulkan && code ."
```

For build and run commands in that distro:

```bash
cmake --preset default
cmake --build --preset debug
VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/dzn_icd.json ./build/debug/space_invaders_demo
```

## Next Steps

1. Add distinct enemy projectile sprites or color variants.
2. Move more simulation state into compact GPU-side structs or packed bitfields.
3. Add audio and a proper victory state when all invaders are cleared.
