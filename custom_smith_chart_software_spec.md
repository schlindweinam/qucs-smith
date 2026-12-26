# Custom Smith Chart Impedance-Matching Software Specification

## 1. Objective

Create a **custom software tool for RF impedance matching** inspired by the **ADS Smith Chart Utility** and related ADS impedance-matching assistants, but tailored for your own workflow. The software should allow a user to:

- enter a source impedance, load impedance, reference impedance, and design frequency;
- visualize the impedance/admittance transformation on a Smith chart;
- add series/shunt lumped elements and transmission-line elements interactively;
- synthesize and edit matching networks graphically;
- inspect the resulting circuit and frequency response in real time;
- export the designed network into a schematic/netlist representation;
- optionally use assisted / automated matching suggestions.

This document is written so an AI coding agent can use it as a **product requirements document (PRD)** and **implementation brief**.

---

## 2. Product Vision

Build a professional engineering application similar in spirit to the ADS Smith Chart tool, focused on **single-frequency and swept-frequency impedance matching** for RF and microwave design.

The custom tool should combine:

1. **Interactive Smith chart manipulation**;
2. **Network synthesis and live circuit construction**;
3. **Real-time response plotting**;
4. **Automatic matching assistance**;
5. **A clean UI for engineering workflows**;
6. **Extensible architecture for future RF features**.

The goal is not to clone ADS exactly, but to create a **modern, standalone matching-design application** with similar core capability.

---

## 3. Inspiration from ADS / Observed Functional Model

The software should replicate the main ideas commonly shown in the ADS Smith Chart Utility and ADS impedance-matching workflows:

- A **central Smith chart drawing area** where the impedance trajectory is plotted and manipulated.
- A **component palette** containing series/shunt reactive elements, transmission lines, and stubs.
- A **network area** that shows the currently synthesized matching network.
- A **response area** that updates S-parameters / return loss / impedance values as the network changes.
- Support for **constant circles** such as Q, VSWR, gain, noise, and related overlays where applicable.
- A **Smart Component** concept: the graphically created network should also exist as a structured network model that can be exported or rendered into a schematic.
- Optional **automated assistants** to propose matching topologies such as L-match, high-pass, low-pass, quarter-wave match, single-stub match, tapered line match, etc.

---

## 4. Target Users

### Primary users
- RF engineers
- Microwave engineers
- Antenna engineers
- Students learning impedance matching
- Researchers prototyping matching networks

### Typical use cases
- Match a complex device impedance to 50 ohms at one frequency.
- Match an antenna impedance to a feed system.
- Quickly compare multiple L-match solutions.
- Use transmission-line / stub matching.
- See how the impedance path moves on the Smith chart as components are added.
- Evaluate bandwidth trade-offs and matching quality over a frequency sweep.
- Export the resulting network for later simulation or implementation.

---

## 5. Core Functional Requirements

### 5.1 Smith Chart Engine
The software shall provide a Smith chart view supporting:

- normalized and unnormalized impedance display;
- impedance view and admittance view;
- plotting of a single point at a design frequency;
- plotting of a swept trace across frequency;
- upper-half inductive region and lower-half capacitive region;
- center point representing matched impedance `Z = Z0`;
- optional grid labels for constant resistance and reactance circles;
- mouse-based selection, zoom, hover, and snapping.

### 5.2 Input Parameters
The user shall be able to define:

- reference impedance `Z0` (default 50 ohms);
- source impedance `Zs = Rs + jXs`;
- load impedance `ZL = RL + jXL`;
- design frequency `f0`;
- sweep start / stop / step or point count;
- component Q or loss models (optional but desirable);
- unit system (Hz, MHz, GHz, pF, nH, mm, degrees, etc.).

### 5.3 Interactive Matching Elements
The user shall be able to add and edit the following elements:

#### Lumped elements
- Series capacitor
- Series inductor
- Shunt capacitor
- Shunt inductor
- Series resistor (optional)
- Shunt resistor (optional)

#### Distributed elements
- Transmission-line section
- Open stub
- Shorted stub
- Quarter-wave transformer
- Tapered line (advanced)

Each element must:
- appear in the network chain;
- have editable parameters;
- update the Smith chart trajectory;
- update calculated impedance / reflection / S11 / VSWR;
- be removable, reorderable where valid, and toggleable.

### 5.4 Network Visualization
The software shall include a network visualization area showing:

- ordered list of matching elements;
- element topology (series or shunt);
- current element values;
- insertion position in the chain;
- simplified schematic representation;
- direction of transformation from source to load or load to source.

### 5.5 Real-Time Response / Analysis
The software shall compute and display in real time:

- input impedance;
- reflection coefficient `Γ`;
- return loss;
- VSWR;
- normalized impedance;
- admittance;
- phase of reflection coefficient;
- optional S11 vs frequency plot;
- optional Smith trace vs frequency;
- optional component sensitivity / tolerance impact.

### 5.6 Overlays and Circles
The chart should support overlays such as:

- constant VSWR circles;
- constant Q circles;
- constant gain circles (future / optional);
- constant noise circles (future / optional);
- stability circles (future / optional);
- custom marker circles and user-defined annotations.

### 5.7 Automated Matching Assistant
A guided assistant should optionally generate candidate solutions for:

- two-element L-match;
- low-pass L-match;
- high-pass L-match;
- bandpass / narrowband match;
- quarter-wave transformer match;
- single-stub match;
- transmission-line based match;
- alternative valid solutions where more than one match exists.

For each candidate solution, the tool should show:

- topology;
- element values;
- estimated bandwidth / Q implications;
- expected S11 or return loss at the design frequency;
- whether the solution is lumped or distributed;
- practical warnings (e.g., unrealistic component values, high Q sensitivity, narrow bandwidth).

### 5.8 Smart Network Model / Export
The designed network should be stored as a structured internal model that can be exported as:

- JSON network definition;
- plain-text netlist;
- simplified schematic description;
- markdown design report;
- optional Python script / MATLAB-like export in a later phase.

---

## 6. Mathematical / RF Engine Requirements

### 6.1 Fundamental Quantities
The RF core must support:

- complex impedance `Z = R + jX`;
- complex admittance `Y = G + jB = 1/Z`;
- normalized impedance `z = Z/Z0`;
- reflection coefficient `Γ = (z - 1) / (z + 1)`;
- inverse transform `z = (1 + Γ) / (1 - Γ)`;
- VSWR from `|Γ|`;
- return loss from `|Γ|`.

### 6.2 Element Transformations
The engine must compute the effect of added elements:

#### Series element
`Z_new = Z_old + Z_element`

#### Shunt element
`Y_new = Y_old + Y_element`, then `Z_new = 1 / Y_new`

#### Capacitor and inductor impedances
- `Z_L = jωL`
- `Z_C = 1 / (jωC)`

#### Transmission line
For characteristic impedance `Zt` and electrical length `βl`:

`Z_in = Zt * (Z_L + j Zt tan(βl)) / (Zt + j Z_L tan(βl))`

#### Short/open stubs
Must be supported in shunt or series form depending on topology.

### 6.3 Frequency Sweep
For a sweep, the engine must recompute the network response at each frequency point and return:

- Smith trace;
- S11 / return loss trace;
- impedance vs frequency;
- optional bandwidth metrics around the design target.

### 6.4 Loss / Practical Components
A practical mode should optionally support:

- finite-Q inductors and capacitors;
- ESR / series loss;
- transmission-line loss (future);
- tolerance analysis (future or phase 2).

---

## 7. UI / UX Specification

### 7.1 Main Window Layout
Recommended layout:

#### Left sidebar — Inputs and project controls
- project name
- reference impedance
- source and load definitions
- frequency settings
- mode (single frequency / sweep)
- normalize toggle
- impedance/admittance toggle
- import/export controls

#### Center — Smith Chart canvas
- large interactive Smith chart
- plotted start and end points
- trace path in distinct color
- markers for each added element
- optional overlay circles
- hover tooltip showing complex values at cursor / marker

#### Right sidebar — Element palette and properties
- add series L / C
- add shunt L / C
- add line / stub / transformer
- selected element editor
- delete / duplicate / reorder actions

#### Bottom panel — Network and plots
Tabbed panels:
- **Network**: chain / schematic view
- **Plots**: S11, return loss, VSWR, impedance vs frequency
- **Solutions**: auto-match candidates
- **Messages**: validation, warnings, design hints

### 7.2 Interaction Model
The user should be able to:

- click on the chart to inspect values;
- drag a matching step if the UI supports continuous adjustment;
- type exact component values in property fields;
- lock source or load;
- switch between impedance and admittance representations;
- place markers at specific frequencies;
- compare before/after matching states.

### 7.3 Visual Behavior
- Use a clean engineering look, not decorative UI.
- Prioritize precision and readability.
- Use a white or dark-neutral chart background with high-contrast trace colors.
- Make the active transformation path visually distinct.
- Show each matching step as a labeled node or checkpoint.
- Keep fonts compact and professional.

---

## 8. AI Coding-Agent Instructions

The AI should build the application in a modular way.

### 8.1 Preferred architecture
Use a layered architecture:

1. **RF/math core**
   - pure computation layer
   - no UI dependencies
   - unit-testable

2. **Application state layer**
   - current project
   - current network
   - selected frequency / sweep
   - undo/redo state

3. **Visualization layer**
   - Smith chart renderer
   - plot renderer
   - schematic/network renderer

4. **UI layer**
   - forms, panels, controls, dialogs

5. **Persistence/export layer**
   - save/load project
   - export reports / JSON / netlists

### 8.2 Recommended implementation options

#### Option A — Desktop engineering app (recommended)
- **Python + PySide6 / Qt** for GUI
- **NumPy** for complex math
- **Matplotlib** or **pyqtgraph** for plots
- custom Smith chart drawing using Qt graphics scene or Matplotlib canvas

Why recommended:
- resembles traditional engineering desktop workflows;
- good for precision input and multiple panels;
- easy local file handling and report export;
- fits a scientific / RF design tool well.

#### Option B — Web application
- **React + TypeScript**
- **D3.js**, **Plotly**, or custom SVG/canvas renderer for Smith chart
- state management with Zustand / Redux
- backend optional unless persistence or heavy optimization is needed

Why use this:
- easier sharing and deployment;
- faster collaboration;
- good for browser-based use.

### 8.3 Development order
The AI should implement in this order:

#### Phase 1 — MVP
- Smith chart drawing
- complex impedance input
- normalization / denormalization
- series/shunt lumped elements
- live impedance transformation
- network list
- return loss / VSWR computation
- single-frequency design mode

#### Phase 2 — Practical engineering use
- frequency sweep
- S11 plot
- transmission lines and stubs
- save/load projects
- export report / JSON
- auto L-match assistant

#### Phase 3 — Advanced features
- multiple matching solution generation
- finite-Q components
- tolerance / Monte Carlo analysis
- gain/noise/stability circles
- schematic export
- design comparison mode

### 8.4 Code quality requirements
- strong separation of math and UI;
- unit tests for all RF transforms;
- reproducible example cases;
- undo/redo support for network edits;
- no hidden hard-coded assumptions beyond defaults;
- all values stored with explicit units;
- robust validation for invalid impedances or singularities.

---

## 9. Data Model

### 9.1 Project object
Suggested fields:

```json
{
  "project_name": "Example Match",
  "z0_ohm": 50.0,
  "source_impedance": {"re": 50.0, "im": 0.0},
  "load_impedance": {"re": 20.0, "im": -15.0},
  "design_frequency_hz": 2.0e9,
  "sweep": {
    "enabled": true,
    "start_hz": 1.0e9,
    "stop_hz": 3.0e9,
    "points": 401
  },
  "network": [
    {"type": "shunt_capacitor", "value_f": 0.8e-12},
    {"type": "series_inductor", "value_h": 4.7e-9}
  ],
  "settings": {
    "display_mode": "impedance",
    "normalized": true
  }
}
```

### 9.2 Network element model
Each element should include:
- unique ID
- type
- topology position
- parameter values
- units
- optional Q / ESR / metadata
- enabled/disabled state

---

## 10. Validation Rules

The application must validate:

- `Z0 > 0`
- frequency > 0
- no invalid division by zero in impedance/admittance conversion
- element values within reasonable engineering ranges
- sweep start < stop
- transmission-line parameters fully defined
- warnings if very large / very small values produce unstable numerics

---

## 11. Output / Reports

The software should generate a concise engineering report containing:

- project metadata
- source/load/reference values
- design frequency and sweep settings
- list of matching elements
- final matched impedance at design frequency
- final reflection coefficient, VSWR, return loss
- plots (if export supports images)
- notes on bandwidth and limitations

The report export should be available as markdown first, with PDF later.

---

## 12. Minimum Acceptance Criteria

A first acceptable version must satisfy all of the following:

1. User can enter a complex load and reference impedance.
2. The software plots the load on a Smith chart correctly.
3. User can add series/shunt L and C elements.
4. The Smith chart path updates correctly after each step.
5. The software computes final impedance, `Γ`, return loss, and VSWR.
6. A frequency sweep plot for S11 is available.
7. The network can be saved and loaded.
8. A markdown design report can be exported.
9. The UI is clear enough for practical repeated use.
10. The RF core is independently testable.

---

## 13. Nice-to-Have Features

- marker-based optimization toward a target point;
- auto-solve for two valid L-match solutions;
- comparison of lumped vs distributed implementations;
- cursor readout for normalized and unnormalized values;
- annotation tools;
- import of measured S1P/S2P data;
- dark mode;
- plugin architecture for future RF utilities.

---

## 14. Example User Story

**As an RF engineer**, I want to enter a complex load impedance at 2 GHz, add a shunt capacitor and a series inductor by either typing values or selecting them from a palette, observe the movement on the Smith chart, verify that the input impedance is transformed close to 50 ohms, and export the final matching network and plots into a report.

---

## 15. Suggested Initial Screens

### Screen 1 — Project setup
- Create/open project
- Enter `Z0`, `Zs`, `ZL`, `f0`
- Choose single-frequency or sweep mode

### Screen 2 — Interactive matching workspace
- Smith chart center
- left inputs
- right palette
- bottom response plots and network list

### Screen 3 — Auto-match assistant
- choose match family
- preview candidate solutions
- apply selected solution to workspace

### Screen 4 — Export/report
- summary
- plots
- network list
- markdown export

---

## 16. Recommended Naming of Main Modules

- `rf_core.py` or `rf_core.ts`
- `smith_chart_renderer.py` or `smithChartRenderer.ts`
- `network_model.py`
- `matching_algorithms.py`
- `analysis_engine.py`
- `project_io.py`
- `report_export.py`
- `main_window.py` / `App.tsx`

---

## 17. References Used to Shape This Specification

These references inspired the functionality described above and should be used by the AI only as **feature references**, not as a requirement to duplicate proprietary UI exactly.

1. Keysight / ADS Smith Chart Utility documentation:  
   https://edadownload.software.keysight.com/eedl/ads/2011_01/pdf/smithchartutil.pdf

2. Keysight / ADS Impedance Matching Utility documentation:  
   https://edadownload.software.keysight.com/eedl/ads/2011_01/pdf/impmatchutil.pdf

3. Keysight Design Software video — Smith Chart Utility for Impedance Matching:  
   https://www.youtube.com/watch?v=s_JIxy4obMs

4. Video reference provided by user — RF Design-6: Smith Chart and Impedance Matching Fundamentals:  
   https://www.youtube.com/watch?v=NX6G9A2U7kM

5. Rohde & Schwarz — Understanding the Smith Chart:  
   https://www.rohde-schwarz.com/us/products/test-and-measurement/essentials-test-equipment/spectrum-analyzers/understanding-the-smith-chart_257989.html

6. Analog Devices — Impedance Matching and Smith Chart Impedance:  
   https://www.analog.com/en/resources/technical-articles/impedance-matching-and-smith-chart-impedance-maxim-integrated.html

7. Antenna-Theory — Smith chart impedance matching basics:  
   https://www.antenna-theory.com/tutorial/smith/smithchart5.php

---

## 18. Final Instruction to the AI Builder

Create a **standalone, professional RF impedance-matching application** that provides a Smith chart-centered workflow comparable in capability to ADS for the specific purpose of interactive impedance matching. Prioritize correctness of the RF math engine, a clear engineering UI, modular architecture, and practical export/report features. Start with an MVP supporting single-frequency and swept-frequency lumped-element matching, then extend to transmission-line and assistant-based synthesis.
