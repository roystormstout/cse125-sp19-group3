# Killstreak

A four-player arena brawler. Upgrade skills and bet on rivals between rounds. The player with the most points after five rounds wins.

![15 seconds of four AI fighters battling in the cemetery arena](gameplay.gif)

## Play on Windows (x64)

Double-click `run-local.cmd` and choose **Local multiplayer**, **Solo** (three AI rivals), or **Practice**. Use the mouse or arrow keys and **Enter**. **Esc** goes back.

| PowerShell shortcut | Mode |
| --- | --- |
| `.\run-local.cmd solo` | Solo free-for-all |
| `.\run-local.cmd spectate` | Watch four AI fighters |
| `.\run-local.cmd practice` | Solo training |

**Controls:** Right-click to move, **S** to stop, **Q/W/E/R** for skills. Left-click to cast or **Esc** to cancel. Press **F1** for help.

## Play with friends

Use the same build on a trusted LAN or private VPN. The game uses TCP port `6666` by default. Don't expose the server directly to the public internet.

1. **Local multiplayer > Host:** Confirm your PC's LAN or VPN IPv4 address. Copy the address from the lobby.
2. **Local multiplayer > Join:** Enter the shared address, for example `192.168.1.20:6666`.
3. Choose a class, press **Enter**, then **Space** to ready up. Once everyone is ready, the host presses **Space** again. AI fills open seats.

Leaving the lobby frees your class and transfers leadership if needed. Leaving a match hands your fighter to AI. On the hosting PC, **End session** disconnects everyone.

The server ends rounds on time. The shop closes after 45 seconds or when everyone is ready. Purchases are sent as you make them.

For a dedicated server, run `.\run-local.cmd server 192.168.1.20:6666` with the server PC's address. The first player to join leads the lobby.

## Build

The launcher builds on first run. Install Visual Studio with **Desktop development with C++**, a Windows SDK, and NuGet package restore. After source changes, rebuild `rendering\CSE125G3.sln` in **Release x64**.

If OpenGL 3.3 is unavailable, put the x64 Mesa3D `opengl32.dll` and `libgallium_wgl.dll` in `rendering\packages\mesa\x64` and rebuild.
