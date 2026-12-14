# Developer runbook

This is the copy/paste command reference for operating the repository. Run all
PowerShell commands from the repository root unless a section says otherwise.
The authoritative prerequisite versions, download checksums, and installation
details remain in [Development environment](DEVELOPMENT_ENVIRONMENT.md).

## Daily desktop UI loop

The MSVC build is the recommended Windows path when you want to see and debug
the UI. It produces PDB debug information and uses the verified Visual Studio
debugger integration.

The canonical one-command workflow is:

```powershell
python tools\run_desktop_ui.py
```

With no argument, the script configures, builds, runs the complete MSVC desktop
CTest preset, and then opens the exact executable that passed. It waits while
the window is open; close the window to finish. Ctrl+C terminates and reaps the
owned UI process.

To perform the same verification without opening a window:

```powershell
python tools\run_desktop_ui.py check
```

The equivalent underlying commands are retained for troubleshooting:

```powershell
cmake --preset host-msvc-desktop-debug
cmake --build --preset host-msvc-desktop-debug
ctest --preset host-msvc-desktop-debug
.\build\host-msvc-desktop-debug\simulator\desktop\Debug\furnace_hmi_desktop.exe
```

The final command opens the interactive LVGL window. CTest uses SDL's headless
driver, so passing tests do not leave a visible window open. The default window
shows the fail-closed state-availability UI at an 800 x 480 development
viewport; the layout is tested down to 640 x 360.

This wrapper verifies only the Windows MSVC desktop preset. It does not run a
Zephyr build, Twister, static analysis, the other host compiler presets, or the
codebase index refresh. Use their dedicated sections below when a change
requires that broader evidence.

For a single command that runs the four host compiler/test presets without
opening a window:

```powershell
python tools\run_foundation.py host
```

## Host-only semantic UI laboratory

The UI laboratory is a separate host executable. It links a deterministic
simulated controller to the shared HMI model and LVGL presentation; its sources
and synthetic data are not part of the Zephyr image. The window always carries
an explicit `SIMULATION - NOT DEVICE DATA` marker. This is the recommended
environment for trying layouts with running programs, graphs, statistics,
faults, stale state, and disconnected state before real hardware exists.

The expanded explorer uses a dark neutral theme and carries a distinct machine
state accent across every page (running amber, paused violet, Manual teal,
fault red). Click/tap the four bottom destinations. Programs use short pages
and Details rather than scrolling; the stage draft editor uses explicit +/-
buttons, never drag gestures. Press `H`, `P`, `R`, `D`, or `S` for Home,
Programs, Running, Device, or Settings; press `I` for the synthetic
service-warning dialog. All
program data, edits, and confirmations are lab previews. In particular,
acknowledging the service dialog does not contact a controller or waive any
maintenance policy.

Build, test, and open the default running-program scenario:

```powershell
python tools\run_ui_lab.py
```

Select another deterministic scenario:

```powershell
python tools\run_ui_lab.py --scenario disconnected
python tools\run_ui_lab.py --scenario idle
python tools\run_ui_lab.py --scenario manual
python tools\run_ui_lab.py --scenario paused
python tools\run_ui_lab.py --scenario fault
python tools\run_ui_lab.py --scenario stale
python tools\run_ui_lab.py --scenario running-overrun
python tools\run_ui_lab.py --scenario cooling
python tools\run_ui_lab.py --scenario overtemperature
python tools\run_ui_lab.py --scenario heating-slow
python tools\run_ui_lab.py --scenario sensor-fault
python tools\run_ui_lab.py --scenario power-loss
python tools\run_ui_lab.py --scenario measurement-lost
python tools\run_ui_lab.py --scenario covered
```

The fault scenarios (`fault`, `overtemperature`, `heating-slow`,
`sensor-fault`, `power-loss`) open with the controller alert; close it to
reach the page underneath.

`measurement-lost` is a paused run counting its assistance time down; `covered` is a run in its
final cooling whose Faults dialog shows the cover counts (WI-E15, WI-F03).

Use `check` to build and test without opening a window:

```powershell
python tools\run_ui_lab.py check --scenario running-normal
```

The default UI-lab window is 800 x 480. The review variants are deliberate
host-only viewport configurations; each uses the same semantic scenarios and
smoke suite:

```powershell
cmake --preset host-msvc-ui-lab-800x640-debug
cmake --build --preset host-msvc-ui-lab-800x640-debug
ctest --preset host-msvc-ui-lab-800x640-debug

cmake --preset host-msvc-ui-lab-1024x600-debug
cmake --build --preset host-msvc-ui-lab-1024x600-debug
ctest --preset host-msvc-ui-lab-1024x600-debug
```

The smoke test also exercises a compact 640 x 360 layout floor. These viewport
sizes are development evidence only; they do not select an embedded display.

The same check can be selected through the all-in-one workflow helper:

```powershell
python tools\run_foundation.py ui-check --scenario running-normal
```

While the laboratory is open, keys `1` through `9` switch between the same
scenarios; `9` (`--scenario cooling`) is a Program run in automatic cooling. The first dashboard is intentionally read-only; simulated values
exercise presentation and recovery states, not controller safety or process
control. The current stage values and planned trajectory are illustrative until
HEATING/HOLD/COOL semantics are accepted.

In VS Code, open **Run and Debug**, select
`Desktop MSVC: debug UI`, set a source breakpoint in
`simulator/desktop/src/main.c`, and press **F5**. Its pre-launch task configures
and builds the executable automatically.

## First-time environment preparation

```powershell
python tools/bootstrap_zephyr.py prepare
.\.venv\Scripts\python.exe tools\bootstrap_zephyr.py check
```

On a new Windows host, prefer Python 3.12. The first `prepare` may establish the
virtual environment and west workspace, then stop with an actionable missing
SDK or DTC message. Provision those dependencies using
[Development environment](DEVELOPMENT_ENVIRONMENT.md), then rerun both
commands. Use `prepare --all-modules` only when a selected Zephyr target needs
modules beyond the foundation's pinned Zephyr and LVGL projects.

## Canonical MinGW host build

This is the canonical compiler-database input used by the codebase indexer.
Keep the MSYS2 MINGW64 `bin` directory on `PATH`.

```powershell
.\.venv\Scripts\python.exe tools\codebase_index.py --prepare-cmake-file-api
cmake --preset host-debug
cmake --build --preset host-debug
ctest --preset host-debug
.\build\host-debug\simulator\desktop\furnace_hmi_desktop.exe
```

Run the optimized parity build with:

```powershell
cmake --preset host-release
cmake --build --preset host-release
ctest --preset host-release
```

Do not reuse a configured build directory after switching compiler families.
Each preset has its own build directory.

## Other MSVC verification

The portable-core-only preset checks shared C code without building LVGL/SDL:

```powershell
cmake --preset host-msvc-core-debug
cmake --build --preset host-msvc-core-debug
ctest --preset host-msvc-core-debug
```

The complete MSVC desktop preset is shown in the daily loop above.

## Focused host tests

List tests or run one named test from the canonical Debug build:

```powershell
ctest --test-dir build\host-debug -N
ctest --test-dir build\host-debug -R desktop --output-on-failure
ctest --test-dir build\host-debug -R host\.ui_strings_catalog --output-on-failure
```

Run all Python tooling regression tests directly:

```powershell
.\.venv\Scripts\python.exe -m unittest discover -s tools\tests -v
```

The desktop executable also exposes the exact modes used by CTest:

```powershell
.\build\host-debug\simulator\desktop\furnace_hmi_desktop.exe --presentation-smoke-test
.\build\host-debug\simulator\desktop\furnace_hmi_desktop.exe --smoke-test
```

## Zephyr build and run

The simplest supported route is **Terminal > Run Task** in VS Code:

- `zephyr: check local environment`
- `zephyr: build qemu_x86 proof`
- `zephyr: run qemu_x86 proof`
- `zephyr: test foundation on qemu_x86`
- `zephyr: GCC static analysis qemu_x86`

For the command-line equivalent, establish the project-local environment and
run west from the actual west top directory:

```powershell
$repoRoot = (Resolve-Path .).Path
$env:ZEPHYR_SDK_INSTALL_DIR = "$repoRoot\.deps\zephyr-sdk-1.0.1"
$env:ZEPHYR_TOOLCHAIN_VARIANT = "zephyr"
$env:QEMU_BIN_PATH = "$repoRoot\.deps\zephyr-sdk-1.0.1\hosttools\qemu"
$env:PATH = "$repoRoot\.deps\tools\dtc-1.7.2\mingw64\bin;$env:PATH"

Push-Location "$repoRoot\.deps\zephyr-workspace"

& "$repoRoot\.venv\Scripts\python.exe" -m west build --pristine=auto `
  --board qemu_x86 `
  --build-dir "$repoRoot\build\zephyr-qemu_x86" `
  "$repoRoot\app\zephyr" `
  -- -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

& "$repoRoot\.venv\Scripts\python.exe" -m west build `
  --build-dir "$repoRoot\build\zephyr-qemu_x86" `
  --target run
```

Exit the QEMU console with **Ctrl+A**, then **X**.

Run the Zephyr foundation tests and GCC static analysis from the same pushed
west directory:

```powershell
& "$repoRoot\.venv\Scripts\python.exe" -m west twister `
  --testsuite-root "$repoRoot\tests\zephyr\foundation" `
  --platform qemu_x86 `
  --outdir "$repoRoot\build\twister" `
  --clobber-output `
  --inline-logs

& "$repoRoot\.venv\Scripts\python.exe" -m west build --pristine=always `
  --board qemu_x86 `
  --build-dir "$repoRoot\build\zephyr-qemu_x86-gcc-sca" `
  "$repoRoot\app\zephyr" `
  -- -DZEPHYR_SCA_VARIANT=gcc

Pop-Location
```

`QEMU_BIN_PATH` is required for Twister to execute the QEMU test rather than
only build it. In a worktree whose `.deps` is a junction to another checkout,
Zephyr names objects after the junction's target, and Twister's default output
directory exceeds the Windows path limit (`ar` fails to read an object): pass
`--short-build-path` with a short `--outdir`, such as `C:\t`. The current GCC analysis has two recorded warnings in upstream
Zephyr libc and none in repository-owned sources.

For Zephyr source debugging, select `Zephyr qemu_x86: break at main` in VS Code
and press **F5**. It builds, starts the generated QEMU debug server, attaches
the SDK GDB, and stops in the real Zephyr application `main`.

## Zephyr native_sim in WSL

native_sim runs only on Linux. In WSL (environment:
[DEVELOPMENT_ENVIRONMENT.md](DEVELOPMENT_ENVIRONMENT.md)), from a Zephyr 4.4.0
workspace at the pinned commit, with its Python environment active and
`ZEPHYR_BASE` set. `<hmi>` is this repository as WSL sees it, for example
`/mnt/c/dev/Furnance_project/furnace_hmi_version_2`.

Once, clone LVGL at the pinned commit outside the workspace (from the Windows
`.deps` copy, or from `https://github.com/zephyrproject-rtos/lvgl`):

```bash
git clone --no-checkout <hmi>/.deps/zephyr-workspace/modules/lib/gui/lvgl ~/work/hmi-deps/lvgl
git -C ~/work/hmi-deps/lvgl checkout 85aa60d18b3d5e5588d7b247abf90198f07c8a63
```

Build and run the application; its window, titled "Zephyr Display", opens on
the Windows desktop. Stop it with Ctrl+C:

```bash
west build -p always -b native_sim/native/64 -d ~/work/hmi-build/gui <hmi>/app/zephyr \
  -- -DZEPHYR_EXTRA_MODULES=$HOME/work/hmi-deps/lvgl
~/work/hmi-build/gui/zephyr/zephyr.exe
```

Without a window, run it with `SDL_VIDEODRIVER=offscreen` (SDL's `dummy` driver has no
renderer, and the display then fails to start).

Run the Zephyr tests on both native_sim variants. The application itself is
build-only there, because it opens a window:

```bash
west twister -T <hmi>/tests/zephyr -T <hmi>/app/zephyr -p native_sim -p native_sim/native/64 \
  -x=ZEPHYR_EXTRA_MODULES=$HOME/work/hmi-deps/lvgl -O ~/work/hmi-build/twister
```

### The controller link, end to end

The HMI application talks to the controller's own simulated program (Phase 21
M21-3). Build that program from a furnace firmware checkout at the revision in
`app/hmi/protocol/wire/CONTROLLER_SYNC.json`, then run the demonstration:

```bash
west build -p always -b native_sim -d ~/work/hmi-build/controller <furnace-firmware>/tests/sim/link_pty
python3 <hmi>/tools/controller_link_demo.py --controller ~/work/hmi-build/controller/zephyr/zephyr.exe \
  --hmi ~/work/hmi-build/gui/zephyr/zephyr.exe --controller-checkout <furnace-firmware>
```

It prints one PASS or FAIL line per check and exits non-zero on a failure. Add
`--window` to watch the HMI window. The HMI's console prints one `hmi-link:` line
per change of link state and once a second. Without the script, the HMI opens
`/tmp/furnace-hmi-controller-link`, or the device given with
`--controller_link_port=<path>` (for example a USB serial port).

#### Paired host workflows (WI-I01 and WI-H07)

**SIMULATION ONLY.** The client suite exercises the command mailbox and link.
The operator suite drives the screens on a memory display and uses a relay
to simulate link loss. Twister builds these two suites without executing
them. Run the workflow checker separately for each.

Use the active WSL west workspace and pinned LVGL checkout described above.
Set `FURNACE_HMI_DIR` and `FURNACE_FW_DIR` to the clean checkouts to test.
The codec manifest identifies the source of the shared files. Record the
actual controller checkout separately, even when the codec bytes match.
Use a fresh output directory so the command cannot reuse older executables.

```bash
(
  set -eu
  h=${FURNACE_HMI_DIR:?set the HMI checkout}
  f=${FURNACE_FW_DIR:?set the firmware checkout}
  lvgl="$HOME/work/hmi-deps/lvgl"
  cd "$f"
  out=$(mktemp -d)
  echo "Paired evidence in $out"
  inputs() {
    for repo in "$f" "$h" "$lvgl"; do
      git -C "$repo" rev-parse HEAD
      status=$(git -C "$repo" status --porcelain)
      test -z "$status" || { echo "Dirty checkout $repo" >&2; return 1; }
    done
  }
  inputs > "$out/revisions.txt"
  python3 "$h/tools/sync_controller_wire.py" --check
  west build -b native_sim -d "$out/controller" "$f/tests/sim/link_pty"
  west build -b native_sim -d "$out/client" "$h/tests/zephyr/controller_workflows"
  west build -b native_sim -d "$out/operator" "$h/tests/zephyr/operator_workflows" \
    -- -DZEPHYR_EXTRA_MODULES="$lvgl"
  cd "$out"
  sha256sum {controller,client,operator}/zephyr/zephyr.exe > binaries.sha256
  failed=0
  for suite in client operator; do
    python3 "$h/tools/controller_workflow_check.py" --suite "$suite" \
      --controller "$out/controller/zephyr/zephyr.exe" \
      --workflows "$out/$suite/zephyr/zephyr.exe" > "$suite-run.log" 2>&1 || failed=1
    cat "$suite-run.log"
  done
  inputs > after.txt
  diff -u revisions.txt after.txt
  sha256sum -c binaries.sha256
  exit "$failed"
)
```

Record both suite summaries, skipped cases, failures, revisions and executable
hashes. The runner uses real time. The operator relay drops traffic deliberately
while held. Check that the reconnect case passes and the relay reports no error.
These results cover the host pair only. A successful demonstration or codec
check alone cannot establish that the screen workflows passed.

## HMI fonts and icons

The typeface (Tomorrow HMI, see app/hmi/presentation/fonts/README.md) and the icon set are shared by the web demo and the LVGL
UI. Their LVGL C files and the web demo's embedded copies are generated and
committed, so ordinary builds need none of the tools below. After changing
`app/hmi/presentation/icons/svg/` or the font list, regenerate and check:

```powershell
.\.venv\Scripts\python.exe -m pip install fonttools brotli resvg-py   # once
.\.venv\Scripts\python.exe tools\build_fonts.py                       # typeface: LVGL fonts + web @font-face
.\.venv\Scripts\python.exe tools\build_lvgl_icons.py                  # icons: LVGL A8 images
.\.venv\Scripts\python.exe tools\build_icon_sprite.py                 # icons: web inline sprite
.\.venv\Scripts\python.exe tools\build_fonts.py --check
.\.venv\Scripts\python.exe tools\build_lvgl_icons.py --check
.\.venv\Scripts\python.exe tools\build_icon_sprite.py --check
```

`build_fonts.py` also needs Node.js; it runs `npx lv_font_conv@1.5.2`. See the
[fonts README](../../app/hmi/presentation/fonts/README.md) and
[icons README](../../app/hmi/presentation/icons/README.md).

Cyrillic comes from Tektur HMI, the fallback of every Tomorrow HMI font. Refresh its instances
with `build_fonts.py --import-tektur <folder>` (the upstream `Tektur[wdth,wght].ttf` and
`OFL-Tektur.txt`, from github.com/google/fonts/tree/main/ofl/tektur), then regenerate.

### Cyrillic keyboard (owner or commissioning configuration)

Cyrillic program names are always drawn. Typing them on the touch keyboard needs the Bulgarian BDS
layout, which is a **configuration the owner sets for a build or at commissioning, not an operator
setting**. It is off by default; with it off the keyboard and the screens are as without it. With
it on, a key labelled "АБВ" (and "ABC" on the Cyrillic layout) switches layouts, and nothing else
changes.

| Build | How to turn it on |
|---|---|
| Zephyr application | `CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD=y` (symbol in `app/zephyr/Kconfig`; for example in the board's or the product's conf file) |
| Host, desktop and UI lab | CMake option of the same name: `cmake --preset host-debug -DCONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD=ON` |
| Web demo | `CYRILLIC_KEYBOARD` at the top of its script; for tests open the page with `?cyrillic-keyboard=1` |

## Codebase index

The canonical index requires both `build/host-debug` and
`build/zephyr-qemu_x86` metadata. Release or MSVC builds do not replace them.
Run the canonical host and Zephyr build sections above first. Then prepare the
queries and explicitly reconfigure both build trees; preparing a query alone
does not create a CMake File API reply.

```powershell
.\.venv\Scripts\python.exe tools\codebase_index.py --prepare-cmake-file-api
cmake --preset host-debug

$repoRoot = (Resolve-Path .).Path
$env:ZEPHYR_SDK_INSTALL_DIR = "$repoRoot\.deps\zephyr-sdk-1.0.1"
$env:ZEPHYR_TOOLCHAIN_VARIANT = "zephyr"
$env:PATH = "$repoRoot\.deps\tools\dtc-1.7.2\mingw64\bin;$env:PATH"
cmake -S "$repoRoot\app\zephyr" -B "$repoRoot\build\zephyr-qemu_x86"

.\.venv\Scripts\python.exe tools\codebase_index.py
.\.venv\Scripts\python.exe tools\codebase_index.py --check
```

Run this metadata block after any pristine Zephyr build, because pristine mode
removes the query and reply with the rest of that disposable build tree.

Generated outputs are:

- `build/metadata/codebase-index.json`
- `docs/_generated/CODEBASE_INDEX.md`

Never edit the generated Markdown by hand.

## Useful discovery commands

```powershell
cmake --list-presets=all
ctest --test-dir build\host-debug -N
git status --short
```

VS Code task names and launch configurations are versioned in
`.vscode/tasks.json` and `.vscode/launch.json`. If a command here and a task
ever disagree, treat that as documentation drift and fix both in the same
change.

## Full local foundation check

The complete non-graphical sequence can be delegated to one project-local
script. It performs host verification, the UI-lab smoke check, the Zephyr
qemu_x86 build/Twister/GCC analysis, Python tooling tests, index regeneration,
and the generated-index/whitespace checks. It never downloads dependencies or
flashes hardware:

```powershell
python tools\run_foundation.py all
```

The individual actions are useful when iterating:

```powershell
python tools\run_foundation.py host
python tools\run_foundation.py ui-check --scenario fault
python tools\run_foundation.py zephyr
python tools\run_foundation.py tooling
python tools\run_foundation.py ui --scenario running-normal
```

The final `ui` action is the only one that opens a visible window and waits for
you to close it. The script requires the project `.venv` for UI-lab, Zephyr,
and tooling actions; prepare it first with `python tools\bootstrap_zephyr.py
prepare` on a new checkout.

This is the practical pre-review sequence after a cross-cutting change:

```powershell
.\.venv\Scripts\python.exe tools\bootstrap_zephyr.py check

cmake --preset host-debug
cmake --build --preset host-debug
ctest --preset host-debug

cmake --preset host-release
cmake --build --preset host-release
ctest --preset host-release

cmake --preset host-msvc-desktop-debug
cmake --build --preset host-msvc-desktop-debug
ctest --preset host-msvc-desktop-debug

.\.venv\Scripts\python.exe -m unittest discover -s tools\tests -v
.\.venv\Scripts\python.exe tools\codebase_index.py --prepare-cmake-file-api
cmake --preset host-debug
cmake -S "$repoRoot\app\zephyr" -B "$repoRoot\build\zephyr-qemu_x86"
.\.venv\Scripts\python.exe tools\codebase_index.py
.\.venv\Scripts\python.exe tools\codebase_index.py --check
git diff --check
git status --short
```

Before the full block, establish `$repoRoot` and the Zephyr environment using
the Zephyr section above, then run its build, Twister, and static-analysis
commands whenever shared target-facing sources or Zephyr configuration change.
The final explicit CMake reconfiguration is required for fresh File API
metadata. Report any check you did not run; do not infer a pass from an old
build directory.

## Native graphite UI review

Run `.\.venv\Scripts\python.exe tools\review_ui_lab.py` from the repository
root to configure, build, and test all three native UI-lab presets, capture the
actual SDL app renderer, and generate `build/graphite-review/final/index.html`.
The tool stops on a failed command; the gallery links native PNGs and the
manifest records source/executable hashes. Pillow is needed only for BMP-to-PNG
encoding; the CTest capture and geometry checks have no Pillow dependency.

Default interactive launch: `python tools\run_ui_lab.py --scenario idle`.
After the review build, launch either larger variant directly:

```powershell
.\build\host-msvc-ui-lab-800x640-debug\simulator\ui_lab\Debug\furnace_hmi_ui_lab.exe --scenario running-normal
.\build\host-msvc-ui-lab-1024x600-debug\simulator\ui_lab\Debug\furnace_hmi_ui_lab.exe --scenario running-normal
```

Open one at a time. The native preset determines layout; resizing a window is
not another viewport test. Start on the loading page opens a request preview;
use the Running scenario to inspect a simulated observed run. For raw capture,
pass `--capture DIRECTORY` to a built executable with an existing destination.
See [per-page evidence and limits](../09-progress/GRAPHITE_UI_VERIFICATION.md).
