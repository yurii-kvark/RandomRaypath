## Random Raypath Project  
  
Random Raypath is a high-performance C++23 project built around an optimized Vulkan renderer (Linux + Windows)   
for interactive visualizing multi-ray paths through a heterogeneous-environment simulation.   
Think of a light ray bending and splitting inside a flat soap bubble medium (Branched flow of light phenomenon).    
  
The core goal is to push the maximum number of rays on screen in real time, with rapid draw-target switching   
and a data-oriented pipeline designed for low overhead and stable frame pacing.   
  
Ray tracing/propagation is scaled to multi-threaded CPU computation,  
and ultimately distributed network workers, batching rays, aggregating area segments, and streaming results into the renderer.  
No persistent result of computation storage, only RAM and VRAM usage at the maximum limit.
  
Simulation reference:  
https://www.youtube.com/watch?v=6aZ45RNHa6U  
https://www.youtube.com/watch?v=UNCNp1tBqKY  
https://www.youtube.com/watch?v=7Cc08CGDKNY  


## Build:

* Get submodules libs: ` git submodule update --init --recursive `
* Get CMake (>= v4.1) and Ninja (>= v1.13)
* Get Vulkan SDK

CMake options:
* RAY_ENABLE_PACKAGING=1/(0) - Enable distributable package generation via CPack.
* RAY_DEBUG_NO_OPT=1/(0) - Enable debug build options. Also enables additional checking or stat code.
* RAY_GRAPHICS_ENABLE=(1)/0 - Build graphics (Vulkan + GLFW), enabling graphics namespace classes.
* RAY_CPU_PROFILE=1/(0) - Enable profile build options.
* RAY_GPU_PROFILE=1/(0) - Enable profile build options.
* RAY_CPU_PROFILE_IMPL=("tracy") - CPU profiler implementation
* RAY_GPU_PROFILE_IMPL=("tracy") - GPU profiler implementation

Debug build:

    cmake -B cmake-build-debug -G Ninja -DRAY_DEBUG_NO_OPT=1
    cmake --build cmake-build-debug

Release Package build:

    cmake -B cmake-build-package -G Ninja -DRAY_DEBUG_NO_OPT=0 -DRAY_ENABLE_PACKAGING=1
    cmake --build cmake-build-package
    cpack --config cmake-build-package/CPackConfig.cmake

Shader compiler lookup:
`glslangValidator` is located automatically via PATH, so no extra option is needed
when the Vulkan SDK is on PATH. Set it explicitly only if that lookup fails:
* Windows: `-DGLSLANG_VALIDATOR="%VULKAN_SDK%/Bin/glslangValidator.exe"`
* Linux Ubuntu: `-DGLSLANG_VALIDATOR="${VULKAN_SDK}/bin/glslangValidator"`

`Tested on Windows 11 | MinGW64_posix v13.0 with CMake 4.1.2, Ninja 1.13.2`
`Tested on Linux Ubuntu 22.04 LTS | g++ v15.2.0 with CMake 4.1.2, Ninja 1.13.2`

## Notes:
Design:
* Graphical engine was not designed to handle a huge number of graphical drawing objects. It needs to optimize object_2d_pipeline::update_object_memory.
* Graphical engine should strictly hold above 260 FPS in true sync. Some spikes are allowed, but not logic processing related.

Known perf hits:
* [renderer::draw_frame] Memory fence for graphical buffer waiting up to 1.4 ms sometimes. Could be fixed by a frame pass or a triple buffer. I am seeking max true response, so I am waiting for the hardware to arrive. Until 260 FPS drop, it's ok.
* [logical_text_line::update_content] Trigger every glyph to update if text changed, up to 1 ms per frame for hud_info draw.
* [object_2d_pipeline::update_object_memory] Pipeline iterates through every draw object to check if update need. Not critical for the engine purposes, but will make issues for a bigger quantity of draw objects.

## Launch Flags:

* **-config="default.toml"** to define the launch config.
* **-headless** - server working without window launching
* **-remote_control** - enable TCP client, that connecting to remote control server over custom JSON protocol. Server target: client_renderer.remote_control_addr in config. remote_control enables to control the client over JSON TCP, for executing remote input, screenshot, call tick etc.
* **-tickless** - allowed to do tick only by external command.

## MCP, remote_control and Autocoding:

### MCP Python server:
It allows ai-agents to build, launch and control remotely for autocoding purpose with automatic feedback loop.
mcp_raypath folder is a python subproject that orchestrate the application and granting api for the agents.

    # to run mcp inspector: (inside mcp_raycast)
    # npx @modelcontextprotocol/inspector python main.py
    # 
    # to launch claude mcp:
    # claude mcp add mcp_raycast --transport stdio -- python {project_root}\\mcp_raypath\\main.py

env_variable: 
to run application need to set COMPILER_BIN or MINGW_BIN to compiler bin folder: "some_full_path\mingw64_posix\bin".
Or add this path to PATH.

### Remote Control integration
MCP server launches the application under confg/mcp_control.toml config that includes:
* headless
* remote_control
* tickless_mode
* fixed_tick (logical 16 ms)
* visible_cursor
* disabled hud_info

With remote_control enabled the application launches standalone TCP client and trying to connect by server_control_addr.
It communicates with the python server by JSON protocol, described in mcp_raypath/CONTROL_PROTOCOL.md.

### Autocode Loop

In this setup the agent after the code changes, able to build, control in runtime: add input, make screenshot, and ensure the task is practically done. 
