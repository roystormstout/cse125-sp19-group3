# Killstreak

![15 seconds of a four-way AI arena fight in Killstreak](gameplay.gif)

## Windows quick start (x64)

Double-click `run-local.cmd` to play a four-way free-for-all on `localhost:6666`.
You pick first. Three independent CPU rivals take the remaining classes.
Everyone can fight everyone. Kills determine round rank; the most points
after five rounds wins. In rounds 3 and 4, hold the center for extra gold.
A coral underline signals an incoming attack. Meteor marks the exact area.
The King's violet ripple marks Silence. A violet lock means Q and W are blocked;
Evade (E) and Projectile (R) still work.
Click a class or use Left/Right, then press Enter for the skill guide.
Press Esc to compare classes or Space when ready.

Right-click to route around cover. Click again to redirect or cancel aim.
Hold right-click and drag to steer, S to stop, Tab to see the full scoreboard.
The broken gold ring marks your feet. Coral lines show threats crossing your position.
In the local arena, a cyan edge marks spawn protection. It expires after 1.8 seconds
or when you attack. Moving, dodging and repositioning do not break it.
Movement and Evade interrupt cast recovery without resetting cooldowns.
During spawn and Charge, your latest movement request waits until the animation ends.
Use Q, W, E and R for skills.
For aimed skills, point and left-click or aim with the arrows and press Enter.
Esc cancels aiming. F1 toggles the controls during combat.
Between rounds, use Tab to visit the shop or Space to start the next round.
Run `.\run-local.cmd spectate` to watch one 90-second round with four CPU players.
At the final scoreboard choose Rematch, Change class, or Esc to quit.

**Optional training:** run `.\run-local.cmd practice` from PowerShell.
Hit the target three times per round. The target returns after two seconds.
From round three it locks onto your position before firing. Step off the gold
line, evade, or interrupt the shot. Clear a drill without dying for a flawless result.
After three hits, press Space to finish early or keep practicing.
Each break grants 10 gold, plus 5 for each of the first three hits. Extra hits
count toward your score, but staying longer doesn't give you extra buying power.

## Building from source

The launcher builds the game if the executable is missing. For source changes,
rebuild `rendering\CSE125G3.sln` in Release x64 with Visual Studio's Desktop
development with C++ workload, a Windows SDK and NuGet package restore.
Run the executable from `rendering\CSE125G3` so it can find the game assets.
The original four-player modes are still available: run one "multi" and
three "client" instances, or one "server" and four "client" instances.
Use the same build for every instance. The lobby and combat packets have
changed and are not compatible with the original 2019 binaries.

Optional local dependencies under `rendering\packages` (not tracked by Git):

  - `assimp-4.1.0\app`: the Assimp 4.1.0 SDK's `bin\x64` and `lib\x64` release
    files load the characters much faster than the bundled debug importer.
  - `mesa\x64`: on systems without OpenGL 3.3, use the x64 Mesa3D Windows
    opengl32.dll and libgallium_wgl.dll. The launcher selects llvmpipe.

Rebuild Release x64 after adding these files to copy them beside the game.

<details>
<summary>Original Visual Studio setup and server notes</summary>

```text
- - - - - - - - Original Visual Studio 2017 setup:

1.) Open the solution file located in 'rendering -> CSE125G3.sln'

2.) From the solution explorer right click on the solution then...

	a.) Provide command line arguments
		i.) Select properties -> Debugging -> command arguments
			-->  For Server: server
			-->  For Client: client
			-->  To run a Client and Server on same process: multi

	b.) Ignore specific warnings
		i.) Select properties -> C/C++ -> Preprocessor
		ii.) Add this line to the end of 'Preprocessor Definitions' (semicolon included) --> ;_CRT_SECURE_NO_WARNINGS

3.) Install all the required packages
	a.) Tools -> NuGet package manager -> Manage Nuget Packages for solution
		*** NOTE: You might get notificaton 'install missing packages', if so do it and it should install them automatically.

	b.) Install the following...
		-> glm
		-> nupengl.core
		-> nupengl.core.redist
		-> spdlog.native
		-> spdlog-native
		-> nlohmann.json

4.) Try to compile and run. If an error shows up saying "assimp-vc140-mt.dll not found", do the following:
  Copy the file assimp-vc140-mt.dll
		-> from rendering/Assimp/lib/
		-> to rendering/x64/Debug/

*** Note: If  you're using a different version of VS (non-2017) see below!



- - - - - - - - Setting up the Visual Studio Environment (non-2017):

-> Be sure to also follow the setup for setting up VS for the first time.

-> The lab machines use Visual Studio 2017. If you have a different version of VS you'll need to install a few things.
-> All of the following can be installed using the Visual Studio Installer (it will modify the existing copy of VS).

1.) Windows SDK: 10.0.16299

2.) Platform toolset: Visual Studio 2017 build tools v=141

3.) Once installed you can right click the project -> properties -> General. Make sure SDK & platform toolset are correct.



- - - - - - - - Sending Requests to Server without running the client:

-> You can test the server connection without running the client by using the *nux commands that'll make requests to the server

1.) After running the server input 'nc <host> <port>' into the terminal to make a request to the server.
  --> You can also run 'nc -C <host> <port>' and it will allow you to write input to stdin and send that to the server.

2.) An alternative would be to use 'curl -v <host>:<port>'
  --> '-v' for verbose mode, shows the GET request and how the server handles it.
  --> Makes a simple GET request to the server.
```

</details>
