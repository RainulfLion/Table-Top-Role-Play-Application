# TokenBoard Distribution Guide

This guide explains how to create distribution packages for TokenBoard.

## Prerequisites

- Windows 10 or later
- Visual C++ 2022 Redistributable (x64) installed
- InnoSetup 6.x installed (for creating the installer)

## Dependency Requirements

TokenBoard requires:
- **Visual C++ 2022 Redistributable (x64)** - Download from: https://aka.ms/vs/17/release/vc_redist.x64.exe
- Windows 10+ (uses Windows system libraries: user32.dll, gdi32.dll, gdiplus.dll, comdlg32.dll)

## Distribution Option 1: InnoSetup Installer

### Building the Installer

1. Ensure `TokenBoard.exe` is built in Release mode (x64)
2. Open InnoSetup Compiler
3. Load `TokenBoard-Setup.iss`
4. Click **Build** → **Compile**
5. The installer will be created in `installer-output/TokenBoard-Setup-v1.0.0.exe`

### What the Installer Does

- Installs TokenBoard.exe to `C:\Program Files\TokenBoard\`
- Creates Start Menu shortcuts
- Optionally creates Desktop shortcut
- Checks for VC++ 2022 Redistributable and prompts to download if missing
- Creates uninstaller entry in Windows Settings

### Updating Version Numbers

Edit `TokenBoard-Setup.iss` and change:
```
#define MyAppVersion "1.0.0"
```

## Distribution Option 2: Portable .zip Package

### Creating the .zip Package

Create a folder with the following structure:

```
TokenBoard-v1.0.0-portable/
├── TokenBoard.exe          (from Release build)
├── README.txt              (instructions below)
└── (optional) examples/
    └── sample-map.json
```

### README.txt for .zip Package

```
TokenBoard v1.0.0 - Portable Edition
=====================================

REQUIREMENTS:
- Windows 10 or later (64-bit)
- Visual C++ 2022 Redistributable (x64)
  Download: https://aka.ms/vs/17/release/vc_redist.x64.exe

INSTALLATION:
1. Extract this folder anywhere on your computer
2. Install VC++ Redistributable if you haven't already
3. Run TokenBoard.exe

USAGE:
- This is a portable version - no installation required
- Data is saved to Autosave.json in the same folder as the .exe
- You can move the folder anywhere without breaking it

FEATURES:
- Virtual tabletop game board for RPG sessions
- Token management with drag-and-drop
- Field of View / Fog of War system
- Wall and door placement
- GM and Player view modes
- Save/Load game states

Support: https://gallowshumorgaming.com
GitHub: https://github.com/RainulfLion/Table-Top-Role-Play-Application
```

### Zip the Package

1. Place files in folder: `TokenBoard-v1.0.0-portable`
2. Compress to: `TokenBoard-v1.0.0-portable.zip`
3. Use maximum compression for smaller file size

## File Sizes (Approximate)

- TokenBoard.exe: ~178 KB
- InnoSetup installer: ~250 KB (compressed)
- Portable .zip: ~100 KB (compressed)

## Uploading to Website

Upload both packages to your website:

```
https://gallowshumorgaming.com/downloads/
├── TokenBoard-Setup-v1.0.0.exe          (Installer)
└── TokenBoard-v1.0.0-portable.zip       (Portable)
```

## Checksum Verification (Optional)

For security, generate SHA256 checksums:

```cmd
certutil -hashfile TokenBoard-Setup-v1.0.0.exe SHA256
certutil -hashfile TokenBoard-v1.0.0-portable.zip SHA256
```

Include these on your download page so users can verify file integrity.

## Version History

- v1.0.0 (2026-01-22): Initial public release

## Notes

- The application creates `Autosave.json` in its directory on first run
- Users can load background images and token images from anywhere
- Map files (.json) are saved by the user to their chosen location
- No registry modifications are made (except by the installer for uninstall info)
