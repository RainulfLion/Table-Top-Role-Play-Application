# Source Files Documentation

This document lists all .cpp source files in the workspaces, along with their purposes.

## New TableTop Build Workspace

### main.cpp
- **Purpose**: Main application entry point, window creation, WndProc for handling window messages, input (mouse, keyboard), drawing functions for map background, grid, tokens, walls, doors, FOV overlay.

### ui_panel.cpp
- **Purpose**: Implements the UI panel window with tabs (Game View, GM View, Tokens), buttons for placing tokens, toggling modes (delete, wall, door), loading/saving, etc.

### token_list.cpp
- **Purpose**: Token Editor panel for displaying and editing tokens (e.g., size, image, name). Opened via Token View and primarily used by the GM. Not used for initiative tracking.

### fov.cpp
- **Purpose**: FOV (Field of View) calculations, ray casting for line-of-sight and shadows.

### Save_Maps.cpp
- **Purpose**: Serialization and deserialization for saving/loading maps, tokens, walls, doors, etc.

## RPG_Shadow_map Workspace

### Map_viewer.cpp

---

## Notes

- A separate initiative tracker panel (`token_initiative.cpp/.h`) is not present in this workspace. If you want, I can add it as a dedicated Game View panel for tracking turn order (with start/next/prev turn controls, sorting, and persistence). 
- **Purpose**: SFML-based application for viewing maps, loading background images, zooming, with imgui UI for controls.

### Token.cpp
- **Purpose**: Token class implementation, includes player counter.

### Other key .cpp files
- **fov_shadow_system.cpp**: FOV system with shadows.
- **fov_system.cpp**: FOV calculations.
- **token_system.cpp**: Token management system.
- **gpu_test.cpp**: GPU testing code.
- And many imgui backends and examples (e.g., imgui_impl_*.cpp for various platforms, example_*.cpp demos).

For detailed usage, refer to the file contents.

Note: Many .cpp files in RPG_Shadow_map are dependencies (imgui, imgui-SFML backends and examples), not core project code. The core files are in the root directory.
