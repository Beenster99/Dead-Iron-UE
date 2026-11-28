# Dead Iron UE

An Unreal Engine 5.8 port of **Dead Iron**: find a dead ex-army truck, work out why it won't start, fix
it by hand, and recover it through the mud, with friends. PC, first person, co-op from the ground up
(one player hosts, friends join). Non-commercial.

Plan: https://claude.ai/artifact/WEeuZUfPk4zqZHfKne6nKR. Folder layout, owners and rules:
[Docs/LAYOUT.md](Docs/LAYOUT.md). Credits and licences: [CREDITS.md](CREDITS.md).

## On the PC

1. Clone to `G:\Dev\Dead-Iron-UE`, double-click `DeadIron.uproject`, and say **Yes** to rebuilding
   the DeadIron module (or right-click the `.uproject`, *Generate Visual Studio project files*, and
   build *Development Editor*).
2. Build the yard: *Tools > Execute Python Script...* and pick `Tools/ue_build_yard.py`, or without
   the editor open:
   `"G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" G:\Dev\Dead-Iron-UE\DeadIron.uproject -ExecutePythonScript="G:\Dev\Dead-Iron-UE\Tools\ue_build_yard.py" -unattended`
3. Build the ground materials the same way with `Tools/ue_build_ground.py` (only touches /Game/Ground).
   `-ExecutePythonScript` needs the script's **absolute** path (a relative one fails with `NameError: name 'Tools' is not defined`).
4. Play. Co-op: [Docs/coop.md](Docs/coop.md). Hands-off co-op and frame-rate check on one PC:
   `powershell -ExecutionPolicy Bypass -File Tools\coop_test.ps1 -Editor "G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" -Perf 30`

## Tests without Unreal

```
cmake -S SimTest -B build/simtest
cmake --build build/simtest --config Release
ctest --test-dir build/simtest -C Release --output-on-failure
```
