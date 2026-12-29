# System Monitor

![Orbit layout in System Monitor, showing CPU, GPU, memory, network, temperature and storage readings](docs/orbit.png)

Press **Super + Space**, type **System Monitor**, then choose the result with the gold pixel sphere. You can also run `omapulse`. The screenshots in this guide show the actual Qt window with simulated readings.

## Make it yours

Click **[Themes](docs/themes.png)** in the upper right, the Omarchy mark in the upper left, or press **T**. The layout and palette are independent.

- **[Horizon](docs/horizon.png)** uses a continuous bar, a thin active underline and stepped history graphs.
- **[Orbit](docs/orbit.png)** uses separate controls and ring gauges around dithered spheres. This is the initial layout.
- **[Vector](docs/vector.png)** uses an angular clock, colored edges and segmented bars.

**Follow desktop** tracks the current Omarchy palette. Selecting an installed theme pins it to this window and future launches. The menu previews each palette with a row of swatches. Use **−** and **+** to set the text size between 13 and 21 px. Click the size to reset it. By default, labels use the desktop monospace font at the shell base size plus 4 px. The pixel rendering is confined to artwork, icons and graphs.

The only preferences the monitor writes are its own layout, theme and size offset in `$XDG_CONFIG_HOME/omapulse/settings.json`, normally `~/.config/omapulse/settings.json`. The desktop theme, wallpaper, top bar and shortcuts are left alone. The app runs only while its window is open.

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
| **Esc** | Close a popup or leave search |
| **?** / **F1** | Show keyboard shortcuts |
| **Q** / **Ctrl+Q** / **Ctrl+W** | Close the monitor |

## Build and test

Use a C++17 compiler, CMake 3.21 or newer and Qt 6 with Quick, Quick Controls, Network, DBus, Concurrent, Test, SVG and Wayland. On Omarchy these are provided by `base-devel`, `cmake`, `qt6-base`, `qt6-declarative`, `qt6-svg` and `qt6-wayland`.

```sh
bin/build
bin/test
/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml
./build/omapulse --snapshot
cmake --install build --prefix "$HOME/.local"
```

`--snapshot` prints a live JSON sample without opening a window. It includes the process count and omits process names. In JSON, unsupported numeric metrics use −1 and missing high temperature thresholds use 0. A faulted temperature channel omits its value.

For desktop-specific verification, run `OMAPULSE_CHECK_INSTALLED_THEMES=1 bin/test -V`. It renders all three layouts in every installed palette and checks text contrast against normal, selected and alert backgrounds. Tests use temporary preferences. To refresh the example images, set `OMAPULSE_TEST_SCREENSHOTS` to an absolute output directory.

[Original interactive mockups](design/pixel.html) and the [launcher concept](design/monitor.html) are preserved for comparison. The wallpaper used in the launcher concept is the [Flexoki Sepia orb by Euan](design/LICENSE-orb). The application draws its own pixel art and uses the installed Omarchy font for the logo.
