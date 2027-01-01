# Dotgroove

A desktop bar for Omarchy that turns the space between widgets into a music visualizer. Switch workspaces, glance at CPU usage and open System Monitor without moving your windows.

![Live Dotgroove bar showing the Omarchy menu, Spaces and CPU usage](docs/bar-left.png)

[See the entire live bar on an ultrawide display](docs/bar.png) · [Watch the visualizer](docs/visualizer.webm) · [System Monitor](#system-monitor)

![Horizon, Orbit and Vector on an isolated Omarchy test desktop with simulated playback](preview.png)

## The bar

- **Keep your layout.** The Omarchy logo opens the usual menu. The clock stays centered as labels change. On smaller screens secondary widgets move into the tray drawer and return when space opens up.
- **Switch windows with Spaces.** The built-in widget shows app icons, program names or window titles. Drag to reposition it and right-click to choose labels and theme tints.
- **Follow your desktop.** Dotgroove uses Omarchy colors and fonts, including wallpaper-aware text on a transparent bar. Choose a continuous strip, rounded groups or a stepped clock.
- **See the beat.** Five dot patterns react to local playback and fade out over 32 logical pixels before each widget group. Listening stops when the session locks or all horizontal bars are hidden or covered by fullscreen windows.
- **Check a reading.** Click the metric beside Spaces to toggle System Monitor on that screen. Click outside it or switch focus to dismiss it on Hyprland.

## Install

Dotgroove is a **full bar** for Omarchy Quattro with Quickshell and Hyprland, tested on Omarchy 4.6.3. Enabling it replaces the active bar. Review the source first. Omarchy plugins run inside your shell with your user permissions.

```sh
omarchy plugin add https://github.com/costerou/dotgroove.git --enable
```

The Git install includes the bar, clock, workspaces and Spaces. It starts in Orbit with a stationary dot pattern. **Build the optional companion below for music, telemetry, layout controls and System Monitor.** No separate Spaces plugin is needed.

### Add the companion

The build needs C++17, CMake 3.21+, Qt 6.8+ with matching private GUI headers, LayerShellQt 6.6+, Wayland and libpulse. On Omarchy the packages are `base-devel`, `cmake`, `pkgconf`, `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`, `wayland`, `layer-shell-qt` and `libpulse`. Playback uses PulseAudio or PipeWire’s PulseAudio service.

Build outside the plugin folder. These commands install the app as `~/.local/bin/omapulse`, the same command used by earlier installations. The last command reloads shell plugins.

```sh
plugin="$HOME/.config/omarchy/plugins/io.github.costerou.dotgroove"
build="$HOME/.cache/dotgroove-build"
cmake -S "$plugin" -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --parallel
cmake --install "$build" --prefix "$HOME/.local"
omarchy-shell shell reloadPlugins
```

Run `omarchy plugin update io.github.costerou.dotgroove` to update the plugin. Repeat the companion build after updates, including Qt upgrades.

### Configure the bar

**Spaces** reuses any existing `tornikegomareli.spaces` layout entry and its settings. On a fresh install, back up `~/.config/omarchy/shell.json` and add `{"id":"tornikegomareli.spaces"}` once to the `bar.layout.left` array after `omarchy.menu`. Leave the numbered workspace entry in place. Dotgroove hides it while Spaces is on the top bar. See [layout, drag behavior and migration from standalone Spaces](docs/bar-integration.md#bundled-spaces). Optional Chromium tab icons use Python 3 and read local Chromium History and Favicons databases.

**Telemetry** shows CPU usage by default in Vector. To show a metric in any layout, save the following in `~/.config/omapulse/telemetry.json` (or `$XDG_CONFIG_HOME/omapulse/telemetry.json`).

```json
{"metric":"cpu"}
```

Choose `cpu`, `memory`, `gpu`, `temperature` or `off`. Sampling pauses when the readout is hidden. Remove the file to restore the layout default.

**Appearance** lives in System Monitor. Launch `omapulse` and press **T** for Themes. Choose **Horizon**, **Orbit** or **Vector**. Follow the desktop palette or pin an installed theme. Adjust text from 13 to 21 px. Settings stay in `~/.config/omapulse/settings.json`, respecting `XDG_CONFIG_HOME`.

**Music visualizer** offers Waves, Domes, Peaks, Lattice and Equalizer. With playback active, the companion reads the default audio output and sends 16 levels to the bar. It never opens the microphone, records audio to disk or sends it over the network. Turn it off for stationary dots.

### Restore or remove

```sh
omarchy bar reset
omarchy plugin remove io.github.costerou.dotgroove
```

The first command alone restores the stock bar. Switch back with `omarchy plugin enable io.github.costerou.dotgroove` while the plugin is installed. The companion and your preferences are independent. To uninstall a companion built above, review `~/.cache/dotgroove-build/install_manifest.txt` and remove only the listed files you installed.

## System Monitor

Click the bar readout or run `omapulse --dropdown` for a panel. For a standalone window that stays open when focus changes, search for **System Monitor** in the launcher or run `omapulse`.

![Orbit showing CPU, GPU, memory, network, temperatures and storage with simulated readings](docs/orbit.png)

Compare [Horizon](docs/horizon.png), [Orbit](docs/orbit.png) and [Vector](docs/vector.png). The monitor examples use simulated readings.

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

### Shortcuts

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

## Development

Use a separate source checkout. Run `bin/build`, `bin/test` and `bin/test-bar --packaged`. See [bar integration and tests](docs/bar-integration.md) for dependencies, building against the installed shell and the local development installer.

## License and credits

Dotgroove is [MIT licensed](LICENSE). The bar adapts the [Omarchy shell](https://github.com/omacom/omarchy) under its [MIT license](bar/LICENSE-Omarchy). Built-in Spaces is adapted from [Tornike Gomareli’s Omarchy Spaces](https://github.com/tornikegomareli/omarchy-spaces/tree/a95724534ff5d2369b4c5e19649a6aa8f1216ca1) under the [MIT license](bar/spaces/LICENSE).

The [Hyprland focus grab protocol](protocols/hyprland-focus-grab-v1.xml) includes its license. The original [launcher concept](design/monitor.html) uses the [Flexoki Sepia orb by Euan](design/LICENSE-orb).
