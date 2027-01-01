# Pixel System Monitor & Bar

Click the **Omarchy logo** to open the Omarchy menu. Click the **activity readout beside Spaces** to toggle System Monitor on that screen without moving tiled windows. On Hyprland, click outside the panel or switch focus to dismiss it. The standalone window stays open. Vector shows CPU usage by default. You can [enable a readout](docs/bar-integration.md#activity-readout) in any layout.

For a standalone window, press **Super + Space**, type **System Monitor** and choose the gold pixel sphere, or run `omapulse`. This works with either desktop bar. Run `omapulse --dropdown` to toggle the panel from a terminal.

![Orbit layout in System Monitor, showing CPU, GPU, memory, network, temperature and storage readings](docs/orbit.png)

The example screenshots use simulated readings. [Compare the five dot patterns with music](docs/dot-patterns.html) or [watch the visualizer demo](docs/visualizer.webm).

## Make it yours

Click **[Themes](docs/themes.png)** in the upper right of System Monitor or press **T**. Choose a layout and an Omarchy palette independently. Both apply to the monitor and the Pixel bar.

- **[Horizon](docs/horizon.png)** uses a continuous bar, a thin active underline and stepped history graphs.
- **[Orbit](docs/orbit.png)** uses separate controls and ring gauges around dithered spheres. This is the initial layout.
- **[Vector](docs/vector.png)** uses an angular clock, colored edges and segmented bars.

**Follow desktop** tracks the current Omarchy palette. Select a swatch row to pin an installed theme across launches. Use **−** and **+** to set the text size between 13 and 21 px. Click the size to reset it. By default, labels use the desktop monospace font at the shell base size plus 4 px.

**Music visualizer** makes the dots across the bar respond to playback. Choose **Waves** (default), **Domes**, **Peaks**, **Lattice** or **Equalizer**. Switch it off for a stationary pattern. While enabled, a local helper reads the default audio output during playback through PulseAudio or PipeWire’s PulseAudio service. It passes 16 levels to the bar. It never opens the microphone, saves audio or sends it off the machine.

**Desktop bar** appears when the plugin is installed. Choose **Omarchy** for the original bar or **Pixel** for the replacement. At the default desktop text size, the Pixel bar is 45 px tall. Pixel includes [Spaces](docs/bar-integration.md#bundled-spaces). When configured, it appears directly beside the top-left Omarchy logo in place of the numbered workspace widget. This arrangement leaves the original bar layout intact. Spaces uses the bar's font and icon sizing, including on hover. Right-click Spaces and choose **App icons → Icon style → Theme tint** to color app icons with the active theme. Filled active workspaces use a contrasting shade so the icons stay visible.

Pixel centers the clock and its neighboring widgets together on each screen. The group stays centered as the workspace labels change or status widgets appear and disappear.

In **Spaces → App icons**, enable **Label all windows on active workspace** and choose **Active window labels → Program names**. Each window gets its own label. Multiple windows of the same program appear as **Ardia 1**, **Ardia 2** and so on. Hover for the window title and preview. Choose **Always** under **Show icons on** to keep icons visible when you leave a workspace. Drag a crowded strip to reach more windows.

To display document or tab titles on the bar, choose **Window titles** instead. **Windows → Title length** controls the maximum length in that mode.

Appearance preferences live in `$XDG_CONFIG_HOME/omapulse/settings.json`, normally `~/.config/omapulse/settings.json`. Omarchy manages the active bar separately. The desktop palette, wallpaper, widgets and shortcuts stay in place.

## Read the monitor

| Page | What you can do |
| --- | --- |
| Overview | Follow CPU and GPU activity, RAM, network, temperatures and root storage. Click a graph to open its details. Network download is scaled to its recent peak. |
| Sensors | See available temperature and fan channels, the source of each threshold, and any hardware alarms. Click **Alerts** to jump to a highest-priority reading. |
| Processes | Search by name, user or PID. Click a heading to sort and a row for CPU activity, resident memory, state, thread count and per-process disk I/O. A pinned selection follows the same process as rows reorder. |
| Resources | See each logical CPU, average clock, 1/5/15 minute load, GPU power, memory, swap, VRAM, root filesystem capacity, disk I/O and network traffic. Scroll for individual drives and interfaces. |

Sampling runs locally about once a second with up to 60 samples in memory. It pauses when the window is hidden or minimized. A dash means a measurement is unavailable, including the first sample for a rate. An idle transfer reports zero. A process can exceed 100% CPU because each logical CPU is counted separately. Graphs use the same scale for both directions of each transfer pair.

The app reads Linux procfs, hwmon, thermal zones, DRM and local filesystem statistics without elevated privileges. Suspended devices and unavailable process details can be absent. The primary GPU is chosen by available VRAM. Network totals exclude loopback. Disk totals count whole physical devices and skip partitions and stacked devices. The storage capacity shown is for `/`. The monitor sends no readings off the machine and does not control fans or processes.

### How warnings work

- **[Critical](docs/critical.png)** readings appear in red with a symbol and a text label. Early warnings and hardware faults appear in amber. A downward symbol identifies a low temperature. Faulty sensors show a dash in place of an unreliable number.
- Temperature channels use their own driver limits and alarms. GPU edge, junction and memory can each have a different threshold. When the driver supplies no critical limit for the exact Ryzen 7 9700X, the monitor uses [AMD’s published 95 °C maximum operating temperature](https://www.amd.com/en/products/processors/desktops/ryzen/9000-series/amd-ryzen-7-9700x.html).
- If the upper warning is missing, the monitor estimates one 10 °C below a known critical threshold. Without a known limit, it can give an advisory for a recognized CPU, GPU or drive type. The table labels these **Estimate**. An estimate by itself never triggers a critical temperature. Unknown channels without thresholds show **No limit**. Low-side limits come only from the driver.
- Fan warnings use driver alarms, faults and credible RPM bounds. A zero RPM reading can be normal when automatic fan stop is enabled.
- Memory, swap, VRAM and root storage usage are marked **High** at 90% and **Critical** at 97%. Full CPU or GPU utilization alone can be an expected workload.

## Shortcuts

| Keys | Action |
| --- | --- |
| **1** / **2** / **3** / **4** | Overview, Sensors, Processes, Resources |
| **T** | Open or close Themes |
| **Ctrl+1** / **Ctrl+2** / **Ctrl+3** | Horizon, Orbit, Vector |
| **↑** / **↓**, then **Enter** | Choose a palette in the theme list |
| **Ctrl++** / **Ctrl+=** / **Ctrl+−** | Adjust text size |
| **Ctrl+0** | Reset text size |
| **Space** | Pause or resume readings |
| **Ctrl+F** | Search processes |
| **Page Up** / **Page Down** / **Home** / **End** | Scroll readings |
| **Esc** | Close a popup, leave search or dismiss the focused drop-down |
| **?** / **F1** | Show keyboard shortcuts |
| **Q** / **Ctrl+Q** / **Ctrl+W** | Close the monitor |

## Build and test

Use C++17, CMake 3.21+, Qt 6.8+ with matching private GUI headers, LayerShellQt 6.6+ and libpulse. On Omarchy the build packages are `base-devel`, `cmake`, `pkgconf`, `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`, `wayland`, `layer-shell-qt` and `libpulse`.

```sh
bin/build
bin/test
/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml
./build/omapulse --snapshot
cmake --install build --prefix "$HOME/.local"
```

`--snapshot` prints a live JSON sample without opening a window. It includes the process count and omits process names. In JSON, unsupported numeric metrics use −1 and missing high temperature thresholds use 0. A faulted temperature channel omits its value.

For desktop-specific verification, run `OMAPULSE_CHECK_INSTALLED_THEMES=1 bin/test -V`. It renders all three layouts in every installed palette and checks text contrast against normal, selected and alert backgrounds. Tests use temporary preferences. To refresh the example images, set `OMAPULSE_TEST_SCREENSHOTS` to an absolute output directory.

## Install or restore the desktop bar

After installing the app into `~/.local` as above, run these commands as your desktop user. The bar needs Omarchy Shell, Quickshell, Python 3 and `jq`. The optional `bin/test-bar` also needs Qt Test, `sway`, `swaymsg`, `wtype` and `grim`. It checks layouts, palettes, simulated playback and logo actions on a private headless desktop.

```sh
bin/test-bar
bin/install-bar
```

The installer builds and validates the plugin, backs up the existing `shell.json` and any previous managed plugin, then selects `cody.omapulse`. Each installation creates a new directory under `$XDG_STATE_HOME/omapulse/backups` (normally `~/.local/state/omapulse/backups`). It leaves older backups and the stock bar intact. Rerun `bin/install-bar` after an Omarchy update to rebuild against the installed widgets. An unchanged active build is left running.

To restore the stock bar, choose **Themes → Desktop bar → Omarchy** or run `omarchy bar reset`. To switch back, open the standalone monitor and choose **Pixel**, or run `omarchy bar use cody.omapulse`.

## Design references

[Original interactive mockups](design/pixel.html) and the [launcher concept](design/monitor.html) are preserved for comparison. The wallpaper used in the launcher concept is the [Flexoki Sepia orb by Euan](design/LICENSE-orb). The application draws its own pixel art and uses the installed Omarchy font for the logo.
