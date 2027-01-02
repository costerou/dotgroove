# Dotgroove bar integration

The root [manifest](../manifest.json) loads `bar/Bar.qml` directly. Git installs need no generation step. The checked-in host is based on [Omarchy](https://github.com/omacom/omarchy) 4.6.3-1 ([MIT](../bar/LICENSE-Omarchy)). It starts with the desktop palette and a static Orbit strip if the optional `~/.local/bin/omapulse` companion is absent. Reload plugins after installing the companion.

## Building against the local shell

In a development checkout, `bin/build-bar` generates a separate plugin in `build/io.github.costerou.dotgroove`. It adapts the installed host, clock and workspaces and includes [Spaces](../bar/spaces/) from this tree. To update the Git distribution after a shell upgrade, run `bin/build-bar --refresh`. Review the generated changes to Bar.qml, PulseWorkspaces.qml, PulseClock.qml, BarModel.js, WallClock.qml and Model.js. Test both `bin/test-bar` and `bin/test-bar --packaged` before publishing. The packaged suite also checks startup without the companion.

For a locally managed install, build and install the companion into `~/.local`, then run `bin/install-bar` with Python 3 and jq available. It backs up the previous managed installation and shell.json under `~/.local/state/omapulse/backups/` before switching bars. It refuses to replace a marketplace clone. Use one installation method at a time.

## Bundled Spaces

The bar includes a fork of [Omarchy Spaces by Tornike Gomareli](https://github.com/tornikegomareli/omarchy-spaces/tree/a95724534ff5d2369b4c5e19649a6aa8f1216ca1)
at commit `a95724534ff5d2369b4c5e19649a6aa8f1216ca1` (1.8.0). The widget,
model, settings, SVGs, Chromium helper and adapted tests are covered by
the [upstream MIT license](../bar/spaces/LICENSE), also shipped with the
installed plugin. This version incorporates local program labels and theme
tints, compact layout, the trailing settings gear and shared IPC. It ships
no standalone widget manifest. Optional agent reporters can keep using the
existing IPC methods.

An existing `tornikegomareli.spaces` layout entry keeps its inline settings.
On a fresh installation, add `{"id":"tornikegomareli.spaces"}` once to
`bar.layout.left` in `~/.config/omarchy/shell.json`. Right-click the widget
to configure it. The optional Chromium favicon lookup reads the local
profile's History and Favicons databases and caches icons locally.

If the standalone plugin is installed, verify the bundled bar first. Then
move its old `tornikegomareli.spaces` folder from `~/.config/omarchy/plugins/`
to `~/.config/omarchy/disabled-plugins/` and run `omarchy-shell shell reloadPlugins`.
This keeps the layout entry and settings intact. The shell's plugin disable
command removes that entry. To use the standalone widget on the stock bar
again, move the folder back and reload plugins.

## Layout and persistence

The host keeps Omarchy's normalized layout and projects the visible sections
from it. On the top bar, Spaces initially takes the place beside the launcher
and the numbered workspace widget stays in the saved layout. If the logo
is removed, Spaces starts the left row. Restore the logo with
`omarchy bar put omarchy.menu --section left --index 0`. Removing Spaces
or moving it into the tray brings the numbered widget back.

An explicit Spaces drag sets `bar.omapulseSpacesPlaced` in the same shell
configuration edit. This makes the saved position authoritative on reload,
even when dropping onto the original position by the clock. Moving the
launcher or inserting a widget between the launcher and Spaces also saves
the position of Spaces so the pair can separate. Removing Spaces by drag
clears the flag. Inline widget settings stay on the original entries.

The host maps drag sources and insertion points back to normalized saved
entries before calling Omarchy's move or remove functions. Temporary drawer
items follow the saved drawer entries. Dropping another widget among those
temporary items appends it to the saved tray.

## Crowded screens

The three center sections stay centered together. Spaces can use tighter
pill spacing. If the left section still overflows, it scales as a group
so the activity readout stays visible and clickable. When the right side
still needs room, selected secondary widgets move into the existing right-side
Omarchy tray. Closing the drawer and widening the screen restores their
original positions. These automatic changes never write settings.

Omarchy uses a single set of widget keys for drag and panel navigation on
all monitors. A widget that needs the drawer on one output moves there on
all outputs. The final fit is per screen. A group can scale down when the
drawer opens, when there is no tray, or when the remaining widgets still
exceed their available space. The native vertical arrangement is unchanged.

## Activity readout

Vector shows CPU usage by default. Horizon and Orbit start with no readout.
To choose one metric for all three layouts, save `{"metric":"memory"}` in
`~/.config/omapulse/telemetry.json` (or under `$XDG_CONFIG_HOME`). Use
`cpu`, `memory`, `gpu`, `temperature` or `off`. Removing the file restores
the defaults. Click the readout to toggle System Monitor on that screen.
The readout follows Spaces in the left section, or comes last on the left
when Spaces is elsewhere. The logo uses the stock Omarchy menu widget.
Display controls follow the saved layout and normal tray overflow rules.
Sampling pauses while the readout is hidden or there is too little room.
GPU and CPU temperature require the matching installed `omapulse` executable
with `--bar-sensor` support.

## Dropdown dismissal

The dropdown uses the [Hyprland focus grab protocol](https://github.com/hyprwm/hyprland-protocols/blob/e06482e0e611130cd1929f75e8c1cf679e57d161/protocols/hyprland-focus-grab-v1.xml)
after its first frame. Only the dropdown surface participates. Help and
Themes render inside that surface. On other Wayland compositors the panel
closes on loss of keyboard focus after activation. The normal app window
does not install either handler.

The [protocol definition and license](../protocols/hyprland-focus-grab-v1.xml)
ship together. Rebuild after Qt upgrades because obtaining the native
Wayland surface uses Qt's private GUI headers.

## IPC and visibility

Bundled Spaces instances use Omarchy's `ShellIpc` election for the existing
`tornikegomareli.spaces` target. Each instance owns the timers for deferred
snapshot, agent and icon updates.

The generated bar exposes the read-only QML boolean `barExposed` and its
`barExposedChanged` notification. It is true when the bar is horizontal,
enabled and unlocked, and at least one visible panel is outside fullscreen
coverage. The host binds `PulseStyle.listening` to it. Each covered screen
suspends its own dot canvas using Omarchy's `underFullscreen` value. The
shared audio helper stops when no eligible screen remains exposed.

## Checks

- `bin/test` runs `node tests/bar/spaces/model.test.js` when Node.js is available.
  It includes the layout tests when Node.js and the installed Omarchy
  model are available. Run `node tests/bar/layout.test.js` for just those cases.
- `node tests/bar/dot-pattern.test.js` checks incremental drawing against
  full renders. `qmltestrunner -input tests/bar/tst_dothorizon.qml` checks
  suspension and resumption of the canvas.
- `bin/test-bar` needs Quickshell, Qt Test, Sway, swaymsg, grim and dbus-daemon.
  It uses a private home, Wayland sockets and session bus in the build directory.
  It builds without user plugins, checks the settings form and pointer drags,
  and exercises the bundled renderer and IPC on two headless outputs.
  Sway cannot supply Hyprland client events or fullscreen workspace state.
