# Build Scripts Documentation

This document lists all build scripts (.bat and .ps1 files) in the workspaces, along with their purposes.

## New TableTop Build Workspace

### build.bat
- **Purpose**: Builds the TokenBoard.exe application using MSVC cl compiler. Compiles main.cpp, ui_panel.cpp, token_list.cpp, fov.cpp, and Save_Maps.cpp with GDI+, user32, gdi32, and Comdlg32 libraries.
- **Usage**: `build.bat [debug|release]` (default: release)
- **Config**: Debug adds /Zi /Od /MDd; Release adds /O2 /MD

### build_vs.bat
- **Purpose**: Wrapper script that automatically locates the Visual Studio Developer Command Prompt and runs build.bat.
- **Usage**: `build_vs.bat [debug|release]` (default: release)
- **Details**: Uses vswhere to find VS installation, falls back to common paths for VS 2022.

## RPG_Shadow_map Workspace

### build.bat
- **Purpose**: Main build script using CMake and Visual Studio. Generates build files with VS 2022, builds in Release config, copies imgui-sfml DLLs, and runs Map_viewer.exe if successful.
- **Usage**: Run from project root; builds and runs the map viewer application.

### build_debug.bat
- **Purpose**: Builds fov_shadow_system.cpp in debug mode using cl, links with SFML libraries, copies DLLs.
- **Usage**: Run to compile FOVShadowSystem.exe with UI support.
- **Details**: Uses SFML paths, compiles with warnings as errors.

### build_ps.ps1
- **Purpose**: PowerShell script to build test_sfml.cpp with SFML. Sets up VS environment, compiles, links, copies debug DLLs.
- **Usage**: Run with PowerShell to build SFMLTest.exe.
- **Details**: Assumes SFML 2.6.1 paths.

### Other .bat files
There are numerous other .bat files in the RPG_Shadow_map workspace, mostly for building specific variants or components:
- **build_simple.bat**: Likely builds a simple version.
- **build_sfml.bat**: Builds with SFML.
- **build_fov_*.bat**: Variants for FOV systems (e.g., build_fov_shadow.bat, build_fov_system.bat).
- **build_token_*.bat**: Token-related builds (e.g., build_token_system.bat).
- **build_ui.bat**: Builds UI components.
- **build_gpu_test.bat**: Builds GPU test.
- **run_*.bat**: Run scripts (e.g., run.bat runs latest build, run_token_system.bat runs token system).
- **download_imgui.bat**: Downloads imgui.
- **setup_and_build.bat**: Sets up and builds.
- **compile_single.bat**: Compiles a single file.
- **rebuild.bat**: Rebuilds.
- And many more for diagnostics, logging, etc.

For detailed usage, refer to the script contents or run with --help if available.
