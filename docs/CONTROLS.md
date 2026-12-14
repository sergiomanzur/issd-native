# Controls and profiles

Open the overlay with **Escape/F1**, gamepad **Guide/Home** or **Back+Start**,
then choose **Controls / Profiles**. This guide describes the current beta.

Select P1–P4 with Left/Right on **Player**. Every slot stores its own preset,
native SNES action bindings, stick deadzone and trigger threshold. Choose
Classic, FIFA or PES, or select an action and press A/Enter to capture a new
physical button, left-stick direction or trigger. Release the confirming button
first. Only the selected player's controller can supply the new binding;
Escape cancels. The custom binding replaces the action's previous sources.
Presets restore their built-in aliases. **Reset this player** restores Classic
and the original thresholds without changing other players.

Deadzones range from 0 to 30,000 on SDL's 32,767-unit axis scale (about 0–91%).
Default 12,000 is about 36%. These are thresholds for digital cartridge inputs;
they do not add analog movement, radial response curves or right-stick actions.
Left-stick and trigger thresholds are independent. Displayed percentages are
rounded down. Opposite directions cancel; overlapping sources remain active
until all relevant sources release. Profiles follow P1–P4 slots across sessions,
not controller GUIDs. Connecting controllers in a different order changes which
physical controller receives a saved profile.

When a wireless controller reconnects before SDL delivers the old removal
event, detached slots are reclaimed before assigning its replacement. Late
removal events cannot remove the replacement. Attached controllers keep their
slots, including identical models; held buttons must be released after reconnect.
A reconnect uses the first vacant slot rather than persistent device identity.

Overlay navigation remains D-pad, A/Enter, B/Back/Escape regardless of gameplay
bindings. Guide and the Back+Start chord stay reserved for overlay access.
Changes are saved immediately. Controls held while paused, changing bindings or
regaining focus must be released before affecting gameplay.

## Keyboard

**Keyboard** captures a key for each native action. Escape cancels; fixed
host shortcuts (F1–F11, Tab and 1–8) cannot be assigned. Arrow/WASD navigation
and overlay confirm/cancel stay fixed while the overlay is open. Reset restores
the original keyboard keys of the player shown. The keyboard and touch feed P1;
P2 can share the keyboard (below), and P3–P4 need gamepads.

### Two players on one keyboard

Open **Keyboard** and set **Keyboard players** to 2. P2 then plays from the
keyboard as well, in addition to any gamepad assigned to P2, while up to four
independent gamepads remain supported across P1–P4. **Keyboard player** chooses
whether the twelve rows edit P1's keys or P2's. The default is one keyboard
player, so an existing setup does not change.

| P2 default | Input |
| --- | --- |
| Arrow keys | Move |
| `.` | B |
| `/` | A |
| `,` | Y |
| `M` | X |
| `N` / `H` | L / R |
| `P` | Start |
| Right Shift | Select |

With two keyboard players P1 keeps only its own keys, so its legacy aliases
(the arrow keys, Right Shift, J, U, K and I) are free for P2 to use or rebind.
A key one player already uses is refused to the other when you bind it. As for
P1, keys held while a menu closes must be released before they take effect.
Many keyboards cannot register every combination of keys pressed at once; if
two players' keys together stop responding, move one player's keys apart.
The settings are `keyboard_players` and `key_p2_*` in `issd_native.cfg`.

Default action keys retain their documented secondary aliases. Remapping an
action disables that action's legacy aliases. Keyboard sampling uses the saved
configuration and checks scancode bounds; it is independent of the pad presets.

## Touch layout

Touch face buttons use native **A/B/X/Y** letters. Their gameplay actions can
change with the original game's control mode, possession or scene, so the overlay
does not assign fixed Shoot/Pass/Dash labels. These are native SNES inputs;
physical controller presets do not remap the touch buttons.

The thumb pad has eight angular directions and a circular dead zone whose radius
is 8% of its diameter. Touch inside the pad to acquire it, then slide toward the
wanted direction. Movement remains captured by that finger until it lifts, even
beyond the artwork. A second finger can hold an action button independently;
releasing that finger does not interrupt movement. Visible arrows, the active
sector and the moving thumb marker show the requested direction. Captured movement
cannot accidentally activate Menu/Hide when dragged onto them. Hiding, disabling,
changing layout and suspending clear held inputs. Rotation clears input and waits
for all fingers to lift before accepting fresh touches.

**Touch Layout** selects each D-pad, action, shoulder, Start/Select, Hide and
Menu control. Adjust horizontal/vertical centers on a 0–1000 viewport scale and
size from 50–200% of its automatic size. `-1` uses automatic placement. Positions
and bounds are recomputed after rotation; controls stay within the viewport.
Reset the selected control or the whole layout to restore defaults. Changes
clear held touches. Desktop can edit the saved layout, but touch rendering is
enabled by default only on Android.

Sizes/positions are per control, rather than a drag-and-drop editor. Users can
choose overlapping placements; Menu/Hide hit-testing has priority. Keep menu
access and thumb reach in mind when placing controls. Device ergonomics still
need testing on different screen sizes.

## Background and resume

Background events pause the resident game and audio, clear controls and save
settings. Foreground completion returns to the paused overlay. Release controls,
then choose Resume. If Android kills the process, resident state is lost;
Continue restores the most recent compatible safe campaign checkpoint. This is
not an arbitrary mid-match autosave or a certified device lifecycle result.

See [supported behavior](SUPPORTED_FEATURES.md) and [acceptance checks](ACCEPTANCE_TESTS.md)
for test evidence and remaining physical-device checks.
