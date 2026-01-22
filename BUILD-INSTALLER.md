# How to Build the TokenBoard Installer

Quick guide to creating distribution packages for TokenBoard.

## Step 1: Build the Release Executable

### Option A: Using Visual Studio

1. Open `TokenBoard.sln` in Visual Studio 2022
2. Set configuration to **Release** and platform to **x64**
3. Build → Build Solution (or press Ctrl+Shift+B)
4. The executable will be in `bin\Release\TokenBoard.exe`

### Option B: Using Command Line

1. Run `build_vs.bat` from the project directory
2. This will build using MSBuild
3. Check for `TokenBoard.exe` in the output directory

## Step 2: Create the InnoSetup Installer

### Prerequisites

Download and install InnoSetup 6.x from: https://jrsoftware.org/isdl.php

### Build Steps

1. **Ensure TokenBoard.exe is in the project root** (same folder as the .iss file)
   - Copy from `bin\Release\TokenBoard.exe` to the root if needed

2. **Open InnoSetup Compiler**
   - Right-click `TokenBoard-Setup.iss` → "Compile"
   - OR open InnoSetup, then File → Open → Select `TokenBoard-Setup.iss`

3. **Click the Compile button** (or press Ctrl+F9)

4. **Find your installer**
   - Output location: `installer-output\TokenBoard-Setup-v1.0.0.exe`

### Installer Size

The generated installer will be approximately 250 KB (compressed).

## Step 3: Create the Portable .zip Package

### Manual Method

1. **Create a new folder**: `TokenBoard-v1.0.0-portable`

2. **Copy files**:
   ```
   TokenBoard-v1.0.0-portable/
   ├── TokenBoard.exe
   └── README.txt
   ```

3. **Create README.txt** (copy from DISTRIBUTION-README.md section)

4. **Compress to .zip**:
   - Right-click folder → Send to → Compressed (zipped) folder
   - Rename to: `TokenBoard-v1.0.0-portable.zip`

### Using Command Line (PowerShell)

```powershell
# Create folder structure
New-Item -ItemType Directory -Path ".\TokenBoard-v1.0.0-portable"
Copy-Item "TokenBoard.exe" ".\TokenBoard-v1.0.0-portable\"

# Create README.txt (manual - see DISTRIBUTION-README.md)

# Create zip
Compress-Archive -Path ".\TokenBoard-v1.0.0-portable\*" -DestinationPath "TokenBoard-v1.0.0-portable.zip"
```

## Step 4: Test the Packages

### Test the Installer

1. Run `TokenBoard-Setup-v1.0.0.exe` on a clean Windows 10/11 machine
2. Verify it checks for VC++ Redistributable
3. Complete installation
4. Launch TokenBoard from Start Menu
5. Test basic functionality (place tokens, save/load)
6. Uninstall and verify clean removal

### Test the Portable Package

1. Extract `TokenBoard-v1.0.0-portable.zip` to a folder
2. Run `TokenBoard.exe`
3. Verify it runs (if VC++ Redistributable is installed)
4. Test saving/loading (check Autosave.json creation)
5. Move folder to different location and verify it still works

## Step 5: Generate Checksums (Optional but Recommended)

```cmd
certutil -hashfile TokenBoard-Setup-v1.0.0.exe SHA256
certutil -hashfile TokenBoard-v1.0.0-portable.zip SHA256
```

Save the checksums to include on your download page.

## Troubleshooting

### "Missing VCRUNTIME140.dll" Error

- Install Visual C++ 2022 Redistributable (x64)
- Download: https://aka.ms/vs/17/release/vc_redist.x64.exe

### InnoSetup Compile Errors

- Verify `TokenBoard.exe` exists in the project root
- Check that paths in `TokenBoard-Setup.iss` are correct
- Ensure InnoSetup 6.x is installed

### Installer Shows Wrong Version

- Edit `TokenBoard-Setup.iss` line 7:
  ```
  #define MyAppVersion "1.0.0"
  ```
- Change version number and recompile

## Updating Version Numbers

Before releasing a new version:

1. **Update InnoSetup script** (`TokenBoard-Setup.iss`):
   ```
   #define MyAppVersion "1.1.0"
   ```

2. **Update folder/file names**:
   - `TokenBoard-v1.1.0-portable/`
   - `TokenBoard-v1.1.0-portable.zip`

3. **Rebuild both packages**

## Quick Checklist

- [ ] Built TokenBoard.exe in Release x64 mode
- [ ] Tested the .exe runs correctly
- [ ] Compiled InnoSetup installer
- [ ] Tested installer on clean Windows machine
- [ ] Created portable .zip package
- [ ] Tested portable package
- [ ] Generated SHA256 checksums
- [ ] Updated version numbers if needed
- [ ] Ready to upload to website!

## Next Steps

See `DISTRIBUTION-README.md` for upload instructions and website integration.
