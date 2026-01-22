# 🎲 TokenBoard - Download

**Virtual Tabletop RPG Game Board**
Version 1.0.0 | By Gallows Humor Gaming

---

## Download Options

### 🔧 Installer (Recommended)
**Size:** ~250 KB
Easy installation with automatic setup. Includes dependency checking and Start Menu shortcuts.

[**Download Installer**](downloads/TokenBoard-Setup-v1.0.0.exe)

### 📦 Portable Version
**Size:** ~100 KB
No installation required. Extract and run anywhere. Perfect for USB drives.

[**Download Portable**](downloads/TokenBoard-v1.0.0-portable.zip)

---

## ⚠️ System Requirements

- **OS:** Windows 10 or later (64-bit)
- **Runtime:** [Visual C++ 2022 Redistributable (x64)](https://aka.ms/vs/17/release/vc_redist.x64.exe)
- **RAM:** 512 MB minimum
- **Disk Space:** 10 MB

> **Note:** The installer will prompt you to download the VC++ Redistributable if needed.

---

## ✨ Features

- **Token Management:** Place and manage character/NPC tokens with drag-and-drop
- **Field of View System:** Advanced fog-of-war using raycasting for realistic line-of-sight
- **Wall & Door Building:** Create dungeon layouts with vision-blocking walls and toggleable doors
- **Dual View Modes:** Switch between GM view (full control) and Player view (fog-of-war active)
- **Customizable Grid:** Adjustable grid size with snap-to-grid movement
- **Background Images:** Load your own battle maps with scaling and panning
- **Save/Load Maps:** Persistent game states saved as JSON files
- **Location Markers:** Mark important locations on your map
- **Token Camera Follow:** Auto-follow player tokens in Game View

---

## 🚀 Quick Start

1. Download and install TokenBoard (or extract portable version)
2. Launch the application
3. Use the UI panel to switch between Game View, GM View, and Token Editor
4. Load a background image for your battle map
5. Place tokens by selecting from the token list
6. Draw walls and doors to create your dungeon layout
7. Switch to Game View to see player perspective with fog-of-war
8. Save your map for future sessions

---

## 🔒 File Verification (SHA256)

**Installer:**
```
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
```

**Portable:**
```
BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
```

To verify: `certutil -hashfile filename.exe SHA256`

*(Replace with actual checksums after building)*

---

## 📚 Support & Resources

- **Source Code:** [GitHub Repository](https://github.com/RainulfLion/Table-Top-Role-Play-Application)
- **Report Issues:** [Issue Tracker](https://github.com/RainulfLion/Table-Top-Role-Play-Application/issues)
- **Website:** [Gallows Humor Gaming](https://gallowshumorgaming.com)

---

## 📸 Screenshots

*(Add screenshots here once available)*

---

## Installation Instructions

### Using the Installer

1. Download `TokenBoard-Setup-v1.0.0.exe`
2. Run the installer
3. If prompted, install Visual C++ 2022 Redistributable
4. Follow the installation wizard
5. Launch TokenBoard from the Start Menu

### Using the Portable Version

1. Download `TokenBoard-v1.0.0-portable.zip`
2. Extract to any folder
3. Ensure Visual C++ 2022 Redistributable is installed
4. Run `TokenBoard.exe`
5. The application will create `Autosave.json` in its directory

---

## Troubleshooting

### "Missing VCRUNTIME140.dll" Error

This means the Visual C++ Redistributable is not installed.
**Solution:** Download and install from [Microsoft](https://aka.ms/vs/17/release/vc_redist.x64.exe)

### Application Won't Start

1. Ensure you're running Windows 10 or later (64-bit)
2. Verify Visual C++ Redistributable is installed
3. Try running as Administrator
4. Check Windows Event Viewer for error details

### Can't Load Background Images

- Ensure image files are accessible (not on network drive with permission issues)
- Supported formats: JPG, PNG, BMP, GIF
- Try copying images to the same folder as TokenBoard.exe

---

## Version History

### v1.0.0 (2026-01-22)
- Initial public release
- Core token management system
- Field of view/fog-of-war
- Wall and door placement
- Save/load functionality
- GM and Player view modes

---

## License & Credits

**Created by:** Rainulf Lion
**Website:** [Gallows Humor Gaming](https://gallowshumorgaming.com)
**GitHub:** [@RainulfLion](https://github.com/RainulfLion)

TokenBoard is free software for tabletop RPG enthusiasts.

---

*Questions? Visit [gallowshumorgaming.com](https://gallowshumorgaming.com) or open an issue on GitHub.*
