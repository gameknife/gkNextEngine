# NextWandering Audio Pack

All NextWandering audio binaries under `assets/sounds/nextwandering/` are excluded from git
and shipped via `assets/paks/nextwandering-audio.pak`:

- Driving / surface / winch / delivery loops (`*.wav`, kept lossless for seamless looping)
- Soundscape beds, spots & music (`soundscape/`)
- Rendered dialogue (`vo/*.mp3` + `vo/manifest.json`)
- Character reference clips (`vo_refs/*.wav`)

`NextWanderingGameInstance::OnInit()` mounts `assets/paks/nextwandering-audio.pak` on startup;
`FPackageFileSystem` prefers loose files on disk and falls back to the pak seamlessly.

## Rebuilding & Publishing

```powershell
# 1. Build Packager (if not already built)
.\gnb.bat build Packager

# 2. Pack assets/sounds/nextwandering/ into assets/paks/nextwandering-audio.pak
powershell -ExecutionPolicy Bypass -File tools\nextwandering-audio-pak\build-nextwandering-audio-pak.ps1

# 3. Publish to GitHub Release (requires GITHUB_TOKEN)
.\gnb.bat paks publish nextwandering-audio
```

## Fetching on a fresh checkout

```powershell
.\gnb.bat paks fetch nextwandering-audio
```
