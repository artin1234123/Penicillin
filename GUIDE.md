# Penicillin 1.6.0 user and build guide

[Overview](README.md) · [راهنمای فارسی](START-HERE-FA.txt)

## Upgrading from earlier versions

- The portable Windows app runs as **Penicillin.exe**.
- The default data folder is `%LOCALAPPDATA%\Penicillin`, with automatic migration from the earlier app's profile when that new folder does not yet exist.
- Existing `.bzink` drawings and BZINK 1–4 formats remain supported.

## Toolbar

- The single column holds 17 tool and action buttons. Open **Shapes → f(x)** to plot a function. Line, Arrow, Library, Calculator, Board and Clear are directly available.
- Toolbar repainting builds a complete frame offscreen and presents it in one operation, addressing the partial white flashes seen while hovering or selecting tools.

## Tool editors and styles

- Tool editors use light cards, teal controls, visual choices and a live stroke preview.
- Pen offers a round tip or a flat fountain/calligraphy nib with an adjustable angle and optional pressure response.
- Line and Arrow now have independent settings. Double-click either tool to edit it.
- Choose solid, dashed, dotted, dash-dot, long dash, dash-dot-dot or wave lines.
- Arrow has separate **Start**, **Line** and **End** visual pickers for independent marker/pattern choices.
- The scientific calculator has a grouped keypad and larger result display. The graph editor now previews the curve before insertion.

## Annotation and teaching features

- Plot a formula from Shapes → f(x), with x limits, automatic/custom y limits, angle mode, optional axes, and a selectable inserted graph.
- Lasso ink and then move, resize, rotate, recolor, or delete it with Undo.
- Save named selections in a local drawing library, preview them, and insert a copy later.
- Use the built-in scientific expression calculator with DEG/RAD, Ans, and result copying.
- Pen, Highlighter, Laser, Line, Arrow and Shapes each have independent width and opacity. Shapes and plotted curves share a style.
- Double-click the tool for its settings. You can also assign shortcuts to the settings dialogs.
- Laser marks clear together after the configured pause. The default is two seconds.
- Hold the configurable Clear shortcut for one second while drawing with Pen to straighten the current stroke.
- See the live angle while drawing a line/arrow; hold Shift to snap to 15-degree increments.

## Existing annotation tools

- Smooth, antialiased freehand paths with rounded ends and joins. Windows Ink movement history retains more samples from fast pen movements.
- Completed ink is cached separately from the active stroke. Rendering is queued, and eraser hit tests skip strokes outside cached bounds.
- Mouse mode keeps ink visible while clicks and scrolling reach the app underneath. Show / hide ink is now a separate action.
- Highlighter, Arrow, temporary Laser, and white/dark board backgrounds.
- Refreshed toolbar and simpler Tools & settings panel, with visible active tool/width, disabled Undo/Redo states, persisted position/collapse state, and DPI-aware sizing that fits the work area.
- Quick Save, Save as, transparent ink PNG, screen PNG, and Copy image.
- A shortcut editor for tools and actions, with conflict checks and immediate persistence.

This release targets the primary monitor. Pen side-button erasing, partial erasing, and multipage documents are not included.

## Start drawing

1. Select Pen, or press **Ctrl+Alt+1** with the default shortcuts.
2. Write with a mouse or Windows Ink pen. Choose a palette color; adjust width in More or with the mouse wheel over the toolbar.
3. Select Mouse, or press **Ctrl+Alt+0**, to interact with the underlying app while your ink stays visible.
4. Open More for saving, backgrounds, visibility, exports, and Keyboard shortcuts.

The toolbar also provides Board theme and Clear all ink directly. Drag the logo handle to move it. Its bottom chevron collapses/expands it; double-clicking the logo does the same. Position and collapse state survive restart. Right-click a color to replace that favorite with the current color. Right-click elsewhere on the toolbar for the context menu and Exit.

The Shapes menu contains Line, Arrow, Circle, Square, Rectangle, and f(x). Circles and squares constrain both dimensions equally. Eraser removes each touched stroke or shape; one continuous erasing gesture is one Undo action. Clear is undoable, and up to 100 edits are retained in history.

## Writing and presentation tools

**Pen:** double-click to set width (1–80 pixels), opacity (5–100%), nib and pressure response, with a live preview. **Round pen** has a consistent round footprint. **Flat nib / fountain** uses a broad nib whose fixed angle produces thin and thick sections as the direction changes; adjust **Nib angle** from 0–180 degrees. Pressure response can further vary the width when a pen/driver supplies Windows Ink pressure. Mouse input has no variable pressure. Handwriting feel depends on tablet, driver and display; physical tablet pressure remains unverified.

**Highlighter:** double-click to set its independent width and opacity; initial values are 16 pixels and 35%. It uses the shared palette color. Separate overlapping highlights naturally darken their intersection.

**Laser** has its own width, opacity and color. Double-click it, set **Clear after idle** to 0.5–30 seconds and choose **Save settings**. The countdown starts when you lift the pen. Drawing another laser stroke restarts it. All temporary marks disappear together and stay out of saves, exports and Undo history.

**Line and Arrow:** double-click either for independent width, opacity and visual style choices. Line provides seven patterns: Solid, Dashed, Dotted, Dash + dot, Long dash, Dash + two dots and Wave. Arrow provides separate **Start**, **Line** and **End** pickers. Start/end options include Default, None, filled triangle/arrow heads and their reverse versions, open/reverse-open heads, slash, bar, backslash, square and circle. Default preserves the original arrow behavior: no start marker and an open end head. Each picker shows its actual geometry.

**Magnetic snapping** is off by default. Double-click **Line**, switch it on and save. Start or finish a line near a line or arrow endpoint, the rim of a circle, or an edge of a square or rectangle. When you draw from outside a circle and approach a tangent point, the endpoint can snap to that exact point of contact. A ring marks the snapped point. Move away to position the endpoint freely. When a magnetic target is in range, the connection takes priority over Shift angle snapping.

**Shapes** opens a quick menu with a single click. Double-click to choose **Circle**, **Square**, **Rectangle** or **f(x)**, then adjust the width, opacity and **Outline style**. Shapes and curves share all seven patterns available for Line. Choose **Save & use shape** to draw, or **Save & open graph** to enter a formula. Drag between two points to size a shape. To resize a placed drawing or graph, select it with Lasso and drag a corner.

Save your choices to apply them to new strokes. Pen, Highlighter, Line, Arrow and Shapes use the main palette. Laser has a separate color.

**Straighten while writing** by drawing with Pen, then pausing for three seconds without lifting the tip or releasing the mouse button. The first and last points connect. Continue dragging to adjust the endpoint, then lift to finish. Pen stays active for the next stroke. A small amount of natural pen jitter is tolerated.

You can also hold the configured Clear shortcut (initially **Ctrl+Alt+3**) for one second while drawing. This shortcut works even from a dot. A short press while writing is ignored. Outside drawing, Clear clears the page and can be undone.

**Angles:** while drawing a Line or Arrow, the live angle is measured counterclockwise from the rightward horizontal direction. Hold Shift for 15-degree snapping.

**Board theme:** cycles Desktop, White, and Dark. Choosing a board enters drawing mode. In Mouse mode the board disappears so the underlying app is visible, while ink remains. The selected board returns when a drawing tool is selected. Board choice is a session view and is not stored in drawing files.

**Show / hide ink:** preserves the drawing and returns to Mouse mode. Selecting a drawing tool shows ink again.

## Selection and reusable drawings

Choose **Lasso**, then loop around or touch the desired ink. Drag inside the selected bounds to move it, drag a corner to resize uniformly, or drag the top circular handle to rotate. Holding Shift while rotating snaps to 15-degree increments. The selection bar offers Color, Save, Delete, 90-degree rotation, and Done. Recoloring preserves each stroke's transparency. Transformations and deletion can be undone.

Choose **Save** on the selection bar to save it to the library and enter a name, including Persian text if desired. More → Library shows saved names and a thumbnail of the selected drawing. **Insert** adds a copy centered on the current primary screen and leaves it selected for placement. Inserting never changes the saved original.

Library entries live in the profile's `library` folder with generated internal filenames; display names cannot escape that folder. Invalid/oversized entries are skipped. The browser examines at most 500 files and keeps only one drawing loaded for preview. Rename/Delete of saved library entries is not included in this version; selection Delete removes ink from the current page only.

## Graphs and scientific calculator

Open **Shapes → f(x)**. The curve uses your saved Shapes width, opacity and outline style. Axes use thin solid lines. Enter an expression such as `x^2`, set the minimum/maximum x values and select DEG or RAD for trigonometry. Toggle **Auto Y / Manual Y** for automatic or custom y limits and **Axes on / Axes off** to include or omit axes. The preview updates as you edit. Click **Add graph** to insert the result as selected ink: move, resize, rotate, recolor, save it, or put it in the library.

The scientific calculator opens from the toolbar or More. Its grouped keypad supports arithmetic, powers, parentheses, constants `pi`, `tau`, `e`, trigonometric/inverse/hyperbolic functions, roots, logarithms, factorials, `min`/`max`, `ncr`/`npr`, and `Ans`. Use `sqrt(9)`, `sin(30)` in DEG, or `ln(e)` as examples. Enter or `=` calculates; **Copy** places the result text on the clipboard. The evaluator reports undefined domains and invalid input; graph sampling splits invalid/discontinuous pieces instead of treating invalid values as ordinary coordinates.

Choose **Calculator → Quadratic...** to solve `ax² + bx + c = 0`. Enter **a**, **b** and **c**, then select **Solve**. For example, `1, -3, 2` gives roots 1 and 2. The solver handles repeated and complex roots. If a is zero, it handles the linear case or reports no solution or infinitely many solutions. **Copy results** copies the coefficients and solutions.

## Your own shortcuts

Open **More → Keyboard shortcuts**. Select an action, click the key field, press the desired combination, and click **Assign**. Changes are saved immediately. **Clear shortcut** removes an assignment; **Reset defaults** restores the initial assignments. Each action has one editable assignment.

For a single-key eraser, select **Whole-stroke eraser**, press **E** in the shortcut field and choose **Assign**. Ordinary keys by themselves or with Shift work when Penicillin's drawing surface, toolbar or panel has focus. You can type normally in text fields and other applications. Tab and Shift+Tab move between controls in the shortcut editor.

Ctrl or Alt combinations and F1–F24 remain global shortcuts. The editor reports duplicate assignments and unavailable global shortcuts and preserves the previous assignment.

All tools and new actions can be assigned, including Lasso, f(x), Library, Calculator, each tool's settings, and selection actions. Save, Save as, Open, exports, visibility, board theme, width, color picker, collapse, More, Help, and the shortcut editor also have configurable shortcuts. New actions begin unassigned.

| Default shortcut | Action |
| --- | --- |
| Ctrl+Alt+0 | Mouse, with visible ink |
| Ctrl+Alt+1 | Pen |
| Ctrl+Alt+2 | Whole-stroke eraser |
| Ctrl+Alt+3 | Clear ink |
| Ctrl+Alt+4 | Undo |
| Ctrl+Alt+5 | Redo |
| Ctrl+Alt+6 | Line |
| Ctrl+Alt+7 | Circle |
| Ctrl+Alt+8 | Square |
| Ctrl+Alt+9 | Rectangle |

**Ctrl+Alt+Esc** is the fixed return-to-Mouse shortcut. Unassigned **Esc** also returns to Mouse while the drawing interface has focus. Tooltips show current shortcuts.

## Save and export

**Save** first asks for an editable `.bzink` file. Further saves in that session write to the same path. **Save as** chooses another path. **Open** replaces the drawing; Undo restores the previous drawing. The Save path is not retained after restart.

After Open has entered the session history, Undo/Redo clears the remembered Save path. The next Save asks for a destination to avoid silently overwriting a different opened drawing.

**Screen PNG** saves the primary screen with committed ink. If a white/dark board is active in drawing mode, that board is the background. **Copy image** puts the same composition on the Windows clipboard. Toolbar, panel, and temporary laser are omitted.

**Ink PNG** saves committed ink on transparency at primary-screen dimensions, excluding desktop and board. Every export includes committed ink even when hidden with Show / hide ink. Screen capture can include visible desktop content; protected video may appear black.

## Recovery and upgrading

Exit the previous version first. Penicillin's default local data folder is:

`%LOCALAPPDATA%\Penicillin`

If that folder does not exist and `%LOCALAPPDATA%\bzinibzbzini` is present, Penicillin copies the entire earlier profile—including recovery/backups, settings, shortcuts, tool preferences and library—to a temporary sibling folder, then publishes the complete copy. The original folder is left untouched. If the Penicillin folder already exists, it is used as-is; the two profiles are not merged. A failed migration stops startup instead of starting with a partial copy. Linked/reparse-point entries are rejected during migration.

Default Penicillin instances also hold the earlier app's instance lock, preventing old and new default sessions from running together. Future changes are saved in the Penicillin folder. An explicit `--profile` uses its chosen folder and skips automatic migration. Paths naming either the Penicillin or earlier app's default folder are rejected: launch normally or choose a separate test folder.

The profile contains `recovery.bzink`, `settings.txt`, `shortcuts.txt`, `tools-v16.txt`, and the optional `library` folder. Penicillin writes tool settings in BZTOOLS 3 format. On upgrade it checks `tools-v15.txt` and then `tools-v14.txt` for earlier preferences if current settings are unavailable. Settings retain independent tool preferences, colors, toolbar position and collapse state. Recovery saves are attempted about 700 ms after edits and on normal exit; recovered ink starts in Mouse mode. Undo/Redo history, selection, board choice and Save path do not survive restart. Explicitly save important drawings as well.

Keep a copy of your profile before upgrading if you may return to an older version. Penicillin reads **BZINK 1–4** and retains the `.bzink` extension. Custom shape, curve, line, arrow and nib styles use **BZINK 4**, which v1.4 and earlier cannot read. Without custom styles, pressure/polyline drawings use BZINK 3, Highlighter/Arrow uses BZINK 2, and older tools can still write BZINK 1. These rules also apply to recovery and library drawings. An unreadable recovery is backed up before continuing; if backup fails, startup stops instead of overwriting it.

Coordinates are absolute screen pixels and do not reflow at another resolution. Import limits are 32 MiB, 20,000 strokes, 300,000 points, finite coordinates within ±100,000, and widths 1–80. Invalid imports preserve current ink.

For isolated development/testing, create a separate folder and run `Penicillin.exe --profile "C:\path\to\existing-test-folder" --no-hotkeys`. A separate explicit profile isolates settings, recovery, shortcuts and the instance lock, allowing a test instance beside the normal app. It does not import the default profile. Profile locks account for case, slash direction and trailing separators, and retain compatibility with the earlier app's explicit-profile locks. `--no-hotkeys` skips global shortcut registration to avoid taking another instance's keys; use its toolbar controls instead. These options are for isolated checks, not required for normal use.

## Windows and pen support

The release is an unsigned Windows x64 executable. It requests per-monitor DPI awareness and fits its interface to the primary work area. Cursor artwork scales independently; ink width is measured in screen pixels. Secondary-monitor annotation is not supported.

A tablet must expose Windows Ink pointer input. Enable Windows Ink in its official driver if needed. Physical tablet tests have not yet been completed for this release. See `VALIDATION.md` for executed checks and `WINDOWS-TEST-CHECKLIST.md` for remaining acceptance tests.

The app has no account, telemetry, upload, or network workflow. To remove it, exit and delete the extracted app; keep or remove the local data folder separately.

## Build the source

The release uses official **llvm-mingw 20261020 / Clang 23.1.4**, with static compiler/C++ runtime linking. Its archive was verified against the official GitHub SHA-256. Runtime notices are in `THIRD-PARTY-NOTICES`.

With an extracted official Windows x64 UCRT toolchain:

```powershell
.\build-local.ps1 -ToolchainDir 'C:\tools\llvm-mingw-20261020-ucrt-x86_64'
```

This builds `build\Penicillin.exe`, compiles/runs all C++ tests, and runs layout tests when Python 3 is available. Warnings are errors. Temporary test data stays under the chosen build directory's `test-temp`; TMP/TEMP are restored afterward. `-TestsOnly` and `-SkipTests` support focused work. `LLVM_MINGW` may specify the toolchain folder; a sibling `.toolchain\llvm-mingw-*-ucrt-x86_64` is also discovered automatically.

For Visual Studio C++/Windows SDK plus CMake, run `build-windows.cmd` in a Developer Command Prompt. If `LLVM_MINGW` is set, the wrapper uses the portable script. `build.sh` supports Linux MinGW cross-building and portable tests; its Windows tests must run on Windows. Those alternative toolchain paths were updated but not executed for this release.

The CMake project and application target are named `Penicillin`. `PENICILLIN_STRICT` controls whether warnings are errors and defaults to ON. Source code uses the MIT license; the supplied logo retains its owner's rights. See `LICENSE.txt` and `THIRD-PARTY-NOTICES`.
