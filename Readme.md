# Game UI (`plasma.gameui`)

The editor for Plasma Engine's game UI: the UI Document canvas editor, UI Style and UI Font assets, importers for
HTML, XAML and Figma, and the editor-side engine plugin that previews documents live.

The runtime, `plGameUiPlugin` (elements, layout, the UI Canvas component, rendering, shaders), is part of the
engine in `Code/EnginePlugins/GameUiPlugin`, because the editor's own UI is drawn with it. The manifest still lists
it under `RuntimePlugins`, which is what loads it in an exported game.

## What is in it

| Asset / tool | What it does |
| --- | --- |
| UI Document | Canvas editor: palette, hierarchy, rect transform, Size (fit to content), Text Fit, styles, bindings, states, animations; language strip with pseudo-localisation |
| UI Style | Shared looks for elements (colours, brush, gradients, text) with a live preview |
| UI Font | Bakes a font file (plus fallback fonts) into a distance-field atlas; can take every character the project's string tables use; runtime fallbacks, bold/italic faces and per-language faces |
| Importers | UI Documents from HTML, XAML and Figma JSON; inline formatting becomes rich text |
| Transform checks | Text fit warnings per language when a UI Document is transformed |

The manual is in `Docs/` (start at `Docs/index.html`).

## UI Document workspace

The native editor and engine plugins build against the same engine SDK. Development builds need the GameUI
mirror API introduced in PlasmaEngine2 commit `68b47229a`. Rebuild both plugins and use the matching
`plGameUiPlugin` from that engine. The editor keeps existing dock layouts. New layouts place the searchable
hierarchy on the left, properties and layout tools on the right, and animations and data below the canvas.

* **Design** — Choose **Insert** to find a widget. Drag it onto the canvas or add it under the selected
  parent. Use the path below the canvas to select an ancestor. With the canvas focused, the arrow keys
  nudge a free widget by one unit, or eight with Shift. Stack and grid children follow their container.
* **Add binding** — Select the widget and property, type a new blackboard key or pick an existing one,
  then choose **Bind property**. **Blackboard** shows the preview values and saved scenarios. A new name
  creates a document binding and a preview entry. The game must supply the key at runtime. This action
  leaves the shared blackboard template unchanged.
* **Animations** — Use **New clip** to create a clip, edit triggers in Properties, and add tracks and keys
  in the timeline. **More** holds tools that do not fit in the toolbar.
* **Test UI** — Try the document with pointer and keyboard input against its preview blackboard.
  Select **Design** to end the test.
* **Play** — In development builds, starting a game in the editor switches open UI Documents to a
  read-only mirror of the main view's screen-space GameUI canvases. Selecting Play without a running game
  inspects the current document preview. It does not start a scene. **Stop** or Escape in the mirror
  leaves inspection without stopping the game. Ending the game also returns to Design.

Click the canvas or live hierarchy to select a widget without sending input to the player. **Pick below**
cycles overlapping visuals. **Bounds** cycles the selected outline, all outlines and no outlines.
The inspector shows layout, style, interaction state and bound key names. Select a layout bar or an event
to freeze the viewer. Event selection uses the first retained sample containing that event. When several
widgets share its target name the current selection stays in place. Step with the left and right arrows
or choose **Go live**. The player continues while the viewer is frozen.

The viewer samples at up to 10 Hz and retains up to 120 samples within a 64 MiB history budget.
Each sample is limited to 16 screen canvases, 2,048 nodes per canvas and 16 MiB of capture data.
The graph counts layout visits. Batches and triangles describe the extracted drawing work.
The mirror replays UI geometry using the engine process's textures. It excludes the scene background,
world-space panels and separately launched players. A changed texture may also change a frozen frame.

## Layout

```
Source/EditorPluginGameUi/     editor plugin (plEditorPluginGameUi)
  UiDocumentAsset/             UI Document asset, window, panels, Text Fit, language strip
  UiFontAsset/                 UI Font asset and its preview
  UiStyleAsset/                UI Style asset
  UiImport/                    HTML, XAML and Figma importers
Source/EnginePluginGameUi/     editor-engine plugin (plEnginePluginGameUi): live preview contexts
Source/GameUiTest/             headless test program (GameUiTest)
EditorIcons/                   icons of the editor panels and element types
Docs/                          user manual
```

## Building

The package builds against an engine checkout:

```bash
PLASMA_SDK_ROOT=<engine checkout> plasmabuild build EditorPluginGameUi
PLASMA_SDK_ROOT=<engine checkout> plasmabuild build EnginePluginGameUi
PLASMA_SDK_ROOT=<engine checkout> plasmabuild build GameUiTest
```

Build the engine's `GameUiPlugin` (or the whole `PlasmaEditor`) first; the package links it.

## Testing

`GameUiTest.exe` opens no window. Run it with the engine's binaries on `PATH`:

```bash
PATH="<engine>/Binaries/Windows_Development:$PATH" Bin/Tests/Windows_x64_Development/GameUiTest.exe -noGui -all -close -noSave
```

It checks the text layout (wrapping, letter spacing, shrink to fit, pseudo-localisation), fit to content (point
anchored and stacked), the Text fit analysis, path fill rules (even-odd holes), world-space panel placement and
pointer rays, and the UI flow.

## Versions

| Version | Engine | Notes |
| --- | --- | --- |
| 1.7.0 | 0.13.0 (with PLASM-127) | Rich text editing support: Text fit lists markup problems and argument placeholders without a value; UI Font runtime fallbacks, bold/italic faces and language faces; HTML and XAML imports keep inline formatting as rich text. Manual pages for rich text, localising UI text, text input and IME, and nameplate canvases. Needs an engine with the PLASM-127 runtime (rich text, IME, text arguments). |
| 1.4.0 | 0.11.0 | Fit to content, Text Fit panel and transform warnings, language strip and pseudo-localisation, world-space and billboard canvases, fallback fonts and string-table characters, text outline and shadow, angled/radial gradients, backdrop blur, vector shape holes and strokes. The runtime moved to the engine; the test target is part of the package. |
| 1.3.1 | 0.11.0 | Previous release. |
