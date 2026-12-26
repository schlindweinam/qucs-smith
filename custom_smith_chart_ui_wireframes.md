# Screen-by-Screen UI Wireframe Specification for a Custom Smith Chart Impedance-Matching Tool

## 1. Purpose

This document provides a **screen-by-screen UI wireframe specification** for a custom RF impedance-matching application inspired by the workflow of the ADS Smith Chart Utility and related ADS impedance-matching tools.

It is intended for:
- AI coding agents
- UI/UX designers
- software engineers implementing the interface
- RF engineers reviewing usability

This file focuses specifically on:
- screen layout
- panel hierarchy
- controls
- expected interactions
- engineering workflows
- visual state transitions

It complements the main product specification file and should be used together with it.

---

## 2. Design Principles

The UI should follow these principles:

1. **Engineering-first layout**  
   Prioritize technical clarity and dense information presentation over decorative design.

2. **Smith-chart-centered workflow**  
   The Smith chart is the primary work surface and must be the central element in the main workspace.

3. **Minimal interaction friction**  
   Common actions such as entering impedances, adding elements, and inspecting results should require very few clicks.

4. **Immediate analytical feedback**  
   Any change in element values or topology should update the chart, response plots, and network state immediately.

5. **Separation of design and analysis**  
   Project setup, matching design, candidate solution review, and export/report tasks should each have clear dedicated screens or modes.

6. **Desktop engineering tool behavior**  
   The UI should feel like a professional RF/EDA application rather than a consumer app.

---

## 3. Global Application Frame

All screens should share a common application shell.

### 3.1 Top Application Bar

**Purpose:** project navigation, file actions, and high-level mode switching.

**Contents:**
- application logo / name
- current project name
- project status indicator (saved / unsaved)
- `New`
- `Open`
- `Save`
- `Save As`
- `Import`
- `Export`
- `Preferences`
- `Help`
- optional theme toggle (light/dark)

**Behavior:**
- always visible
- save state indicator updates when the project changes
- disabled actions visually muted when not applicable

---

### 3.2 Main Navigation Tabs / Modes

Recommended top-level navigation:

1. **Setup**
2. **Workspace**
3. **Auto Match**
4. **Compare**
5. **Report**
6. **Settings**

If preferred, this can be a left navigation rail instead of tabs.

---

### 3.3 Status Bar

**Purpose:** show live engineering status and validation messages.

**Contents:**
- design frequency
- reference impedance
- current selected point on chart
- current final impedance
- current return loss
- warning icon / message summary
- calculation status / ready indicator

---

## 4. Screen 1 — Project Setup Screen

### 4.1 Purpose

This is the first screen shown when creating or opening a project. It defines the electrical starting conditions before the user enters the interactive matching workspace.

### 4.2 Layout Structure

Recommended layout: **two-column screen**

- **Left column (form panel)**: all project inputs
- **Right column (preview panel)**: summary, initial Smith chart preview, recent projects

### 4.3 Left Column — Project Inputs

#### Section A — Project Metadata
- Project name
- Description / notes
- Designer / author field (optional)
- Tags (optional)

#### Section B — Reference System
- Reference impedance `Z0`
- Units selector (Ohm)
- Preset buttons: `50 Ω`, `75 Ω`, `Custom`

#### Section C — Source Definition
- Source impedance real part `Rs`
- Source impedance imaginary part `Xs`
- input mode toggle:
  - rectangular (`R + jX`)
  - polar (`magnitude ∠ angle`)
  - reflection coefficient `Γ`

#### Section D — Load Definition
- Load impedance real part `RL`
- Load impedance imaginary part `XL`
- input mode toggle:
  - rectangular
  - polar
  - reflection coefficient

#### Section E — Frequency Definition
- Design frequency `f0`
- Unit selector: Hz / kHz / MHz / GHz
- sweep mode checkbox: `Enable frequency sweep`

If sweep is enabled:
- start frequency
- stop frequency
- number of points or step size
- linear / log sweep selector

#### Section F — Display Defaults
- normalized chart on/off
- initial mode: impedance / admittance
- show labels on chart
- show constant VSWR circles by default
- show constant Q circles by default

#### Section G — Action Buttons
- `Create Project`
- `Open Existing`
- `Load Example`
- `Cancel`

### 4.4 Right Column — Preview / Context Panel

#### Panel A — Initial Smith Chart Preview
- small chart preview
- plot source point
- plot load point
- show center match point
- optional connecting annotation lines

#### Panel B — Derived Summary
- normalized source impedance
- normalized load impedance
- initial reflection coefficient
- initial VSWR
- initial return loss

#### Panel C — Recent Projects
- recent file list
- last opened timestamp
- quick open action

### 4.5 Interaction Notes
- any change in source/load/frequency updates the preview panel live
- invalid entries should show inline validation below the field
- `Create Project` becomes enabled only when required fields are valid

---

## 5. Screen 2 — Main Interactive Workspace

### 5.1 Purpose

This is the primary design screen and the heart of the tool. It must support fast, precise Smith chart-based matching design.

### 5.2 Overall Layout

Recommended layout: **three-column + bottom dock**

- **Left sidebar** — electrical inputs and project controls
- **Center main canvas** — Smith chart
- **Right sidebar** — component palette and properties
- **Bottom dock** — plots, network list, messages, and markers

### 5.3 Left Sidebar — Inputs / Project Control

#### Section A — Global Design Parameters
- project name (editable)
- design frequency
- reference impedance
- source impedance
- load impedance
- mode toggle: single frequency / sweep

#### Section B — Display Controls
- impedance / admittance toggle
- normalized / unnormalized toggle
- show/hide labels
- show/hide grid overlays
- show/hide markers
- trace color selector
- overlay toggles:
  - VSWR circles
  - Q circles
  - gain circles (future)
  - noise circles (future)
  - stability circles (future)

#### Section C — Workflow Controls
- `Reset Match`
- `Undo`
- `Redo`
- `Lock Source`
- `Lock Load`
- `Recalculate`
- `Open Auto Match`

### 5.4 Center Panel — Smith Chart Canvas

This is the most important visual area.

#### Canvas Elements
- full-size Smith chart
- chart center clearly visible
- source marker
- load marker
- transformation path / trace
- per-element path segments
- element step markers
- frequency marker(s) for sweep mode
- hover cursor readout
- optional annotations / labels

#### Required Interactions
- click a point to inspect values
- hover over a trace segment to show:
  - impedance
  - admittance
  - normalized value
  - element responsible for movement
  - frequency (if sweep trace)
- select a path segment or marker
- zoom / pan if useful
- right-click context menu:
  - add marker
  - copy value
  - center chart
  - remove selected item

#### Visual States
- **Idle**: chart with existing network
- **Element selected**: corresponding path segment highlighted
- **Add mode active**: preview movement shown before committing
- **Invalid state**: selected move would be mathematically invalid or unstable

### 5.5 Right Sidebar — Component Palette and Properties

This sidebar should be split vertically into two stacked panels.

#### Upper Panel — Component Palette
Group components by category.

##### Group 1 — Lumped Series
- Series capacitor
- Series inductor
- Series resistor

##### Group 2 — Lumped Shunt
- Shunt capacitor
- Shunt inductor
- Shunt resistor

##### Group 3 — Distributed
- Transmission line
- Open stub
- Shorted stub
- Quarter-wave transformer
- Tapered line

##### Group 4 — Actions
- `Add to End`
- `Insert Before Selected`
- `Insert After Selected`
- `Duplicate Selected`
- `Delete Selected`

#### Lower Panel — Selected Element Properties
When an element is selected, show:
- element name
- topology type
- value field
- unit selector
- Q factor / ESR fields (optional)
- characteristic impedance (for transmission lines)
- electrical length / physical length
- frequency reference for distributed elements
- enable/disable toggle
- slider for quick coarse tuning
- exact numeric input for precision tuning

**Live feedback:** changing a value updates the chart and plots immediately.

### 5.6 Bottom Dock — Tabbed Analysis Panels

The bottom dock should contain tabs.

#### Tab 1 — Network
Show the current matching chain.

**Contents:**
- ordered list of elements
- series/shunt icons
- values and units
- input -> output direction
- compact schematic row
- element selection on click

#### Tab 2 — Plots
Show real-time analysis plots.

**Default plots:**
- S11 magnitude vs frequency
- return loss vs frequency
- VSWR vs frequency
- input impedance real/imag vs frequency

Allow choosing displayed plots via checkboxes.

#### Tab 3 — Markers
- marker list
- frequency-specific marker values
- impedance / Γ / VSWR readouts
- add/remove marker controls

#### Tab 4 — Messages
- warnings
- design hints
- numeric issues
- topology recommendations
- validation errors

#### Tab 5 — Notes
- design notes
- engineer comments
- rationale for chosen topology

### 5.7 Typical Workflow on This Screen

1. User arrives with source/load already defined.
2. Smith chart shows current mismatch.
3. User selects `Shunt Capacitor` from palette.
4. Tool previews the movement.
5. User commits the element.
6. User selects `Series Inductor`.
7. Chart updates toward center.
8. Bottom plots update in real time.
9. Network tab shows the element chain.
10. User refines values numerically.
11. User saves the design or opens Auto Match.

---

## 6. Screen 3 — Auto Match Assistant

### 6.1 Purpose

This screen helps the user generate one or more candidate matching solutions automatically.

### 6.2 Layout Structure

Recommended layout: **wizard-like split screen**

- left side: assistant settings
- center: candidate list
- right side: preview / performance summary

### 6.3 Left Panel — Assistant Inputs

#### Section A — Matching Objective
- match load to source
- match load to reference impedance
- conjugate match toggle
- design at single frequency or over band

#### Section B — Topology Filters
Checkboxes / multi-select:
- L-match
- high-pass match
- low-pass match
- bandpass narrowband
- quarter-wave match
- single-stub match
- line/stub-based match
- allow distributed solutions
- allow lumped solutions

#### Section C — Design Constraints
- min / max capacitance
- min / max inductance
- min / max line impedance
- preferred Q range
- bandwidth priority vs simplicity slider
- avoid impractical values toggle

#### Section D — Action Buttons
- `Generate Solutions`
- `Clear`
- `Back to Workspace`

### 6.4 Center Panel — Candidate Solution Table / Cards

Each candidate should display:
- candidate ID
- topology type
- element count
- element values
- design frequency score
- expected return loss
- estimated bandwidth quality
- practical complexity score

Allow two view modes:
- compact table
- card list

### 6.5 Right Panel — Candidate Preview
When a candidate is selected:
- mini Smith chart showing its path
- simplified schematic
- key metrics
- warnings / assumptions
- `Apply to Workspace`
- `Compare`
- `Export Candidate`

### 6.6 Interaction Notes
- selecting a candidate should not overwrite the current design until explicitly applied
- candidate ranking should be clear and sortable
- warnings for unrealistic values must be prominent

---

## 7. Screen 4 — Solution Compare Screen

### 7.1 Purpose

This screen compares multiple manually built or auto-generated matching networks.

### 7.2 Layout Structure

Recommended layout: **top comparison controls + multi-panel visualization**

#### Top Row — Compare Controls
- choose Solution A
- choose Solution B
- add Solution C (optional)
- choose metric priority:
  - return loss
  - bandwidth
  - simplicity
  - practical component values
- synchronize markers toggle

#### Middle Left — Smith Chart Comparison
- overlay multiple transformation paths
- distinct colors per solution
- legend
- checkbox per solution to show/hide

#### Middle Right — Metric Summary Cards
For each solution:
- topology
- element count
- final impedance at `f0`
- return loss at `f0`
- worst-case sweep mismatch
- notes

#### Bottom — Plot Comparison
- overlaid S11 plots
- overlaid VSWR plots
- optional bar chart for complexity / component count

### 7.3 Interaction Notes
- hovering one solution highlights its curve and corresponding card
- selecting a winning solution allows `Apply as Active Design`

---

## 8. Screen 5 — Report / Export Screen

### 8.1 Purpose

This screen prepares a clean engineering summary for saving or sharing the design.

### 8.2 Layout Structure

Recommended layout: **document preview screen**

- left panel: report options
- center panel: report preview
- right panel: export actions

### 8.3 Left Panel — Report Options
Checkbox list:
- include project metadata
- include source/load values
- include Smith chart image
- include S11 plot
- include VSWR plot
- include network list
- include notes
- include warnings / assumptions
- include candidate comparison summary

### 8.4 Center Panel — Report Preview
A scrollable preview containing:
- title
- metadata block
- electrical setup summary
- final schematic/network
- key performance metrics
- plots
- notes / conclusions

### 8.5 Right Panel — Export Actions
- `Export Markdown`
- `Export PDF`
- `Export JSON`
- `Export Netlist`
- `Copy Summary`
- `Save Snapshot Image`

### 8.6 Interaction Notes
- preview updates live with selected content options
- unsupported export types should be disabled rather than hidden

---

## 9. Screen 6 — Settings / Preferences

### 9.1 Purpose

Global application settings that affect behavior but not a specific design file.

### 9.2 Layout Structure

Tabbed settings page.

#### Tab A — General
- startup behavior
- autosave interval
- default file format
- theme
- language

#### Tab B — RF Defaults
- default reference impedance
- default frequency unit
- default sweep point count
- default chart mode
- default overlay settings

#### Tab C — Numerical / Analysis
- numeric precision
- interpolation behavior
- solver tolerances
- trace point density

#### Tab D — Export Defaults
- preferred report template
- preferred plot size
- default export folder

#### Tab E — Advanced
- developer tools
- debug logging
- plugin settings (future)

---

## 10. Modal Dialogs / Secondary UI Elements

### 10.1 Add Marker Dialog
Fields:
- frequency
- label
- color
- snap to nearest simulated point toggle

### 10.2 Import Data Dialog
Supports:
- project JSON
- impedance CSV
- optional S1P/S2P file import in later versions

### 10.3 Warning Dialog
Use for:
- invalid topology transitions
- singular numeric conditions
- sweep settings too dense / heavy
- overwriting unsaved work

### 10.4 Quick Element Edit Popover
Appears when double-clicking an element in the network list.

Contents:
- value field
- unit
- enable toggle
- delete button

---

## 11. Visual Hierarchy and Styling Guidance

### 11.1 Typography
- compact engineering-friendly sans-serif font
- monospaced font for numeric readouts optional
- use consistent numeric alignment for real/imag values

### 11.2 Color System
Recommended semantic colors:
- blue: active trace
- green: matched / good state
- amber: warning / near limit
- red: invalid / severe mismatch
- gray: disabled / inactive

### 11.3 Chart Styling
- thin but visible grid lines
- stronger central axes / key circles
- selected path segment highlighted with thicker stroke
- per-solution colors must remain distinguishable in compare view

### 11.4 Spacing
- dense but readable
- prioritize visible data over large whitespace
- keep inputs grouped by engineering meaning

---

## 12. Responsive Behavior

This application is primarily intended for desktop / large-screen use.

### Preferred minimum usable size
- 1440 × 900 px

### Recommended size
- 1920 × 1080 px or larger

### Small-screen behavior
If the window becomes too small:
- sidebars collapse into tabs
- bottom dock becomes switchable panels
- chart remains highest priority and largest region

---

## 13. Accessibility / Usability Notes

- all controls must have tooltips
- keyboard navigation should work for forms and lists
- numeric inputs should support arrow-key increment/decrement
- color should not be the only differentiator between compared solutions
- legends and labels should remain readable when exported

---

## 14. Screen Transition Flow

Recommended flow:

1. **Setup** → create/open project
2. **Workspace** → manually build and inspect match
3. **Auto Match** → generate alternatives if needed
4. **Compare** → compare candidates or revisions
5. **Report** → export final design
6. **Settings** → optional global adjustment at any time

Secondary flow:
- from Workspace → directly export if manual solution is sufficient
- from Auto Match → apply candidate back into Workspace
- from Compare → choose winner → return to Workspace or Report

---

## 15. Wireframe Summary for AI Builder

### Minimum screens to implement first
1. Project Setup
2. Main Interactive Workspace
3. Auto Match Assistant
4. Report / Export

### Highest-priority UI components
1. Smith chart canvas
2. element palette
3. live properties editor
4. network list
5. S11/VSWR plots
6. candidate solution panel
7. report preview

### Important implementation note
The UI must feel like a **technical design tool**, not a generic dashboard. The Smith chart workspace is the center of the user experience and should receive the most visual priority and engineering detail.
