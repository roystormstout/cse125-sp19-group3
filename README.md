# Killstreak

A four-player arena brawler. Upgrade skills and bet on rivals between rounds. The player with the most points after five rounds wins.

![15 seconds of four AI fighters battling in the cemetery arena](gameplay.gif)

## Play on Windows (x64)

Double-click `run-local.cmd` to face three AI rivals. Choose a class, press **Enter** for the skill guide, then **Space** to start.

| PowerShell | Mode |
| --- | --- |
| `.\run-local.cmd spectate` | Watch four AI fighters |
| `.\run-local.cmd practice` | Solo training |

**Controls:** Right-click to move, **S** to stop, **Q/W/E/R** for skills. Left-click to cast or **Esc** to cancel. Press **F1** for help.

## Build

The launcher builds on first run. Install Visual Studio with **Desktop development with C++**, a Windows SDK, and NuGet package restore. After source changes, rebuild `rendering\CSE125G3.sln` in **Release x64**.

If OpenGL 3.3 is unavailable, put the x64 Mesa3D `opengl32.dll` and `libgallium_wgl.dll` in `rendering\packages\mesa\x64` and rebuild.

For network play, run `CSE125G3.exe` from `rendering\CSE125G3` using the same build for all players: one `multi` and three `client` instances, or one `server` and four `client` instances.
