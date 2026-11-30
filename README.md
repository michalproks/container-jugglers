# Container Jugglers

An automated container-terminal prototype for Unreal Engine 5.8. The demo is laid out as one continuous rectangle, with full-width water along the northern quay, the central truck district and its straddle-carrier yard, and the southern rail yard, with a plain expansion band between each district. The central truck road and southern rail each have active entrances and exits at their west and east edges. All three scenarios run independently and simultaneously. In the straddle-carrier yard, three trucks queue for a delivery, a buried pickup, and a pickup of the first delivery. At the quay, a docked ship unloads four containers and takes on three preloaded exports. Three trucks circulate on a one-way loop with rounded turns and queue at the crane and yard handoffs, while a reach stacker serves both faces of the packed, three-high yard. At the rail yard, a single through track and gantry serve an arriving train: unload three imports, make exactly one reshuffle to reach a buried export, load three exports, then depart forward. Each scenario holds its final state when finished; press **R** to restart all three.

The camera starts over the central truck yard. Pan north to the quay or south to the rail yard; the camera stays within the shared map bounds.

## Run on Windows

Install Unreal Engine 5.8 and the Visual Studio C++ game development workload with a Windows SDK. Open `ContainerJugglers.uproject`, build the project modules when prompted, and press **Play**. The project opens on Unreal's empty Entry map; the game builds the terminal when play starts. No content import is required.

Standalone Game and packaged builds use V-Sync to cap FPS at the active display's refresh rate. Play in Editor keeps the editor's existing behavior.

| Input | Action |
| --- | --- |
| W / A / S / D | Pan relative to the view |
| Q / E | Orbit right / left |
| Z / X or mouse wheel | Zoom out / in |
| Middle mouse drag | Orbit horizontally and vertically |
| 1 / 2 / 3 | Run the simulation at 1x / 2x / 4x |
| Pause or Space | Pause or resume at the previous speed |
| R | Restart all three scenarios at normal speed |

## Playtest a release build on Windows

In the GitHub Copilot app, accept the repository configuration if prompted, then click **Run** and select **Playtest** if a menu appears. Or run this from the repository root in PowerShell:

```powershell
.\Scripts\Playtest.ps1
```

In Copilot chat, ask it to run `.\Scripts\Playtest.ps1` in the current worktree. The script builds and packages the Win64 **Shipping** game into `Saved\Playtest\Windows`, then opens it in a separate window. For a non-default Unreal Engine 5.8 installation, run `.\Scripts\Playtest.ps1 -EnginePath 'D:\Unreal\UE_5.8'`.

The latest build output is written to `Saved\Playtest.log` so Copilot doesn't mistake Unreal's internal build ports for web previews.

If PowerShell blocks local scripts, use `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Scripts\Playtest.ps1`. This applies only to that PowerShell process.

## Package for Win64

From the repository root in PowerShell, with the engine installed in its default location:

```powershell
$UE = 'C:\Program Files\Epic Games\UE_5.8'
$Project = Join-Path (Get-Location).Path 'ContainerJugglers.uproject'
$Archive = Join-Path (Get-Location).Path 'Saved\Package'
& "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive "-archivedirectory=$Archive" -unattended
```

Run `Saved\Package\Windows\ContainerJugglers.exe`. The same Win64 build is intended for Proton; on Steam Deck, 30 FPS at 1280×800 is a performance target, not a fixed frame-rate cap. The demo plays automatically; to use the camera or playback controls on Deck, map the keyboard and mouse controls through Steam Input or connect peripherals.

`ContainerJugglersSim` owns the authoritative jobs, yard, and vehicle state. The `ContainerJugglers` frontend presents read-only snapshots and owns the camera, controls, and HUD. Both modules run in the same process, with no network service.
