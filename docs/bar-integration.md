# Desktop bar integration

Run `bin/build-bar` to assemble the plugin in the project's build directory.
The generator reads the installed Omarchy host, clock and workspace widget.
If the Spaces plugin directory exists, it also builds a local renderer using
that installation's QML and model. An incomplete installation, a missing
edit location or multiple matches stop generation before any output changes.
After upgrading either dependency, rebuild and run the headless checks before
deploying. A build made without Spaces needs rebuilding after Spaces is added.

## Layout and persistence

The host keeps Omarchy's normalized layout and projects the visible sections
from it. On the top bar, Spaces initially takes the place beside the launcher
and the numbered workspace widget stays in the saved layout. Removing Spaces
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

The three center sections stay centered together. Vector's activity readout
yields space first. Spaces can use tighter pill spacing. When the right side
still needs room, selected secondary widgets move into the existing right-side
Omarchy tray. Closing the drawer and widening the screen restores their
original positions. These automatic changes never write settings.

Omarchy uses a single set of widget keys for drag and panel navigation on
all monitors. A widget that needs the drawer on one output moves there on
all outputs. The final fit is per screen. A group can scale down when the
drawer opens, when there is no tray, or when the remaining widgets still
exceed their available space. The native vertical arrangement is unchanged.

## IPC and visibility

Generated Spaces instances use Omarchy's `ShellIpc` election for the existing
`tornikegomareli.spaces` target. Each instance owns the timers for deferred
snapshot, agent and icon updates.

The generated bar exposes the read-only QML boolean `barExposed` and its
`barExposedChanged` notification. It is true when the bar is horizontal,
enabled and unlocked, and at least one visible panel is outside fullscreen
coverage. The host binds `PulseStyle.listening` to it. Individual outputs
still use Omarchy's per-panel `underFullscreen` value.

## Checks

- `bin/test` includes the layout tests when Node.js and the installed Omarchy
  model are available. Run `node tests/bar/layout.test.js` for just those cases.
- `bin/test-bar` needs Quickshell, Qt Test, Sway, swaymsg, grim and dbus-daemon.
  It uses a private home, Wayland sockets and session bus in the build directory.
  With Spaces installed it exercises the real renderer on two headless outputs.
  Sway cannot supply Hyprland client events or fullscreen workspace state.
