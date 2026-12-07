# AQUARIA — UI/UX Specification

## 1. Visual hierarchy
- Primary gameplay composition: aquarium occupies about 75% of visible area.
- Secondary UI: compact status strip and contextual controls.
- Detailed management panels open on demand and should not permanently cover the aquarium.
- Use restrained cyan/teal accents, deep navy surfaces, warm highlights for alerts, and natural aquatic colors.
- Avoid excessive glow, dense microtext, and too many simultaneous panels.

## 2. Main aquarium screen
Persistent elements:
- Small top bar: level/progression, currency, settings.
- Compact left or lower status chips: fish health, water quality, tank size/volume.
- Context toolbar: Aquarium, Fish, Plants, Equipment, Filtration, Build, Research.
- Aquarium viewport remains visually dominant.
- Optional hide-UI showcase mode.

*Status (M34): the game keeps the player's progress without being asked: it goes on from the last save at start ("Welcome back: your aquarium goes on from Day 3, 14:00…") and saves every 5 minutes while anything changes and on quitting, without announcing routine saves. Settings' first card, Your aquarium, says how the aquarium is kept, when it was last saved (the game time and the player's clock), any failure and the save folder, with Save now and Start a new aquarium (confirmed; the aquarium before is set aside, never deleted). A save that cannot be loaded, a failed save and a second copy of the game are said as problems.*

## 3. Water quality panel
Show:
- Overall status with text and icon, not color alone.
- Temperature, pH, ammonia, nitrite, nitrate, dissolved oxygen, clarity.
- Short trends over time.
- Safe/target bands configured per tank/species.
- Cause-and-effect explanations and recommended next action.
- Avoid a single opaque “water quality percentage” as the only metric.

## 4. Filtration panel
Compact card with:
- Filter name/type and tank.
- Flow L/h and status.
- Mechanical media condition.
- Bio-media maturity/activity.
- Chemical media capacity remaining.
- Power and maintenance.
- Actions: inspect, clean, replace media, repair.
- Explanation of the current water-quality effect.
The aquarium remains visible behind or beside this panel.

## 5. Fish detail panel
- Species common/scientific name.
- Individual fish name/ID.
- Health, hunger, stress, age/size.
- Preferred temperature and pH ranges.
- Diet, temperament, social group needs, habitat zone.
- Recent events and actionable care suggestions.
- Avoid presenting care information as a wall of text; use sections and tooltips.

## 6. Fish encyclopedia
- Search/filter by freshwater/saltwater (if saltwater is later supported), size, difficulty, temperament, habitat zone, water range.
- Species cards use clear artwork and concise care summaries.
- Show compatibility reasons rather than only a green/red label.

## 7. Construction mode
- Left category panel: substrate, rocks, driftwood, plants, equipment, decorations.
- Central aquarium viewport with placement ghost.
- Compact contextual controls: place, rotate, move, scale (when supported), undo, redo, cancel.
- Right properties panel for selected item.
- Provide snap toggle and precision controls.
- Clearly show invalid placement reasons.

## 8. Equipment store
- Filters, heaters, lighting, pumps, oxygenation, feeders, CO2 (later).
- Cards show price, footprint, rated capacity, power, and maintenance.
- Compare equipment based on relevant specs, not arbitrary star scores alone.

## 9. Accessibility and usability
*Status (M24): the Settings panel (O) has the interface size, text size, high contrast, camera speed, inverted tilt, reduced motion, message time and message switches; tooltips follow them, and each setting says what it changes. Problems (a death, a failed part, a missed feeding) are always said, in any aquarium, and other messages wait while one is on screen. Bands show a symbol and a word as well as a colour (M3); pause and speed are on the toolbar and keys 1-4. Since M25, Enter gives the keyboard to the HUD: Tab or the arrows reach every button, Enter or Space uses it, and Esc goes back to the game. A ring marks the button, and a line says what it does or why it cannot be used. The camera has preset views (C: front, top, sides) and a slow drift (V); the drift is opt-in, and reduced motion jumps to a view instead of gliding. Nothing on a gamepad starts navigation. No alert flashes. Since M26 the panel's Sound section has the volume, the water and bubbles', the equipment's and the interface's, and Mute; buttons click quietly, a confirmation sounds armed, a button the keyboard presses that cannot be used sounds refused, and problems and reports chime when shown (once for a step's messages, a problem over a report), so a sound never carries what the screen does not also say. Since M27 reduced motion also stills the light's ripples on the bottom, which stay shown; the specks and bubbles still move, as they show the filter's flow and the air. Since M28 the panel's Graphics section has the quality, how edges are smoothed, the resolution scale, the frame rate limit and vertical sync; Auto shows what it chose for this computer ("Auto (Low)"), each says what it costs, and in the editor the panel says they apply only when the game runs on its own. Since M31 the Graphics section begins with the window (Borderless, Fullscreen or Windowed) and the resolution (the screen's own in Borderless; in Fullscreen what the screen lists, up to its own; in Windowed what it lists and the common sizes, any that fits). A change asks in the middle of the screen whether to keep it, counting down, with Keep and Go back, whatever else is shown or hidden, and goes back by itself after 15 seconds, which is said; Alt+Enter and F11 switch between a window and the full screen, and the setting follows.*
- UI scale setting.
- Text size options.
- High contrast option.
- Color-independent indicators (icons, labels, patterns).
- Keyboard navigation for all key panels.
- Adjustable camera sensitivity and motion.
- Pause and simulation speed controls.
- Avoid flashing alerts; allow notification preferences.

## 10. Interaction principles
- One click to inspect; clear secondary action to modify.
- Destructive actions require confirmation or undo.
- Use consistent units and terminology.
- Provide contextual help for technical terms.
  *Status (M35): the Help panel (F1, or the status strip's Help button) has getting started in nine steps, every control in five groups (the camera, the aquarium, the panels and saving, construction mode, the buttons by keyboard) and "Words the game uses", a glossary of the panels' terms. Its controls come from one table that a test checks against the keys the game reads, and the controls line at the bottom and construction's keys are made from it. The player guide (`Docs/PLAYER_GUIDE.md`, `PLAYER_GUIDE.txt` beside the packaged game) says the same and more; the panel's Open the guide opens it in the player's text editor, and a test checks it word for word against the game's steps, controls and glossary. The panels' own tooltips and "what to do" lines stay the help in context.*
- Keep a clear distinction between warning, critical alert, and informational hint.
