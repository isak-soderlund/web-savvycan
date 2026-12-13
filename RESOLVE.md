# web-savvycan

The Resolve fork of SavvyCAN (collin80/SavvyCAN, branch `QT6WIP`, forked at 9c3b0af on 2026-10-28) for
**resolve-can**: SavvyCAN in the browser (Qt for WebAssembly, Web Serial) and on the desktop.

- **Licence:** GPL, as SavvyCAN with QCustomPlot.
- **Public** GitHub fork `isak-soderlund/web-savvycan` (owner 2026-10-28), so every build we offer has its GPL source.
- **Upstream:** worked on completely separately. No pull requests, issues or contact upstream (owner).
- `main` is ours (started from upstream `QT6WIP` 9c3b0af); upstream's own branches are kept as they came with the fork.

## Where the requirements and plans are (repo `isak-soderlund/resolve-can`)

| Document | What |
| --- | --- |
| `docs/requirements.md` SW-10 | Exactly SavvyCAN's interface, exceptions only for CAN FD and browser limits (browser: windows are tabs, owner 2026-10-30, "Tabs instead of windows" below); CAN FD out of the box; light/dark switch; logging straight to disk; no crash on a busy bus |
| `docs/savvycan-fork-plan.md` | Decisions and the staged rollout (connection + logging, graphs, DBC, RE tools, ...) |
| `docs/research/savvycan-improve.md` | Root causes of the crashes and slow graphs (G, M, W ids), FD gaps, theming |
| `docs/research/savvycan-web.md` | WebAssembly spike (patch + screenshot), browser limits, logging, hosting |

## Stages: where they are (2026-10-30)

- **Stage 4, reverse-engineering tools: all ten on** (below): Frame Data Analysis, Temporal Graph, the live tools
  (Sniffer, Flow View, Range State, Single/Multi State) and the file-based tools (Capture Bisector, File Comparison,
  DBC Comparison, Frame Search).
- **Stage 3, DBC: on** (below): DBC File Manager, the editors, Interpret Frames, graphs by signal name, Signal Viewer,
  Save Decoded Frames.
- Stages 3 and 4 were built on three branches (`stage3-dbc`, `stage4-live`, `stage4-files`) and merged on `stage34`
  (2026-10-30): the browser suite, the desktop tests (plain and ASan) and the real-rc1 rig specs pass on the merge, the
  rig with new specs for the DBC windows and every live and file-based tool ("Stage 3 and 4 together" below).
- **Stage 2, graphs: on** (plus Load Log File, brought forward). **Stage 1, the MVP: done.**
- Stages 5 (sending), 6 (protocols) and 7 (files) are off: `enabledfeatures.h`.

## MVP: log from rc1 in the browser (stage 1)

The smallest version that is useful: connect to rc1 from Chrome, watch the frames, log them to disk.

| # | Feature | Notes |
| --- | --- | --- |
| 1 | **WebAssembly build** | Qt 6.12 `wasm_singlethread` + Emscripten 5.0.5 (the spike's toolchain); Qt SerialBus and MQTT left out of the wasm build; Asyncify for the dialogs that use `exec()`; the desktop build of the same tree keeps working |
| 2 | **Web Serial port** | A `QSerialPort` stand-in backed by Web Serial (SavvyCAN uses ~15 of its calls: open, baud, DTR, readAll, write, readyRead, errorOccurred, ...), so the GVRET/LAWICEL code stays as it is. A "Choose device" button calls `requestPort()` (needs a user gesture), filtered to rc1's USB ID |
| 3 | **Connection window** | SavvyCAN's own dialog, offering GVRET and LAWICEL (slcan) on the Web Serial port; the other connection types hidden in the browser |
| 4 | **Single-threaded GVRET** | No `QThread` in the wasm build (the spike's three changes); incoming bytes parsed in batches from the JS read loop; no per-byte debug string (fix M-series) |
| 5 | **Bus setup** | Nominal bit rate, CAN FD on/off, data bit rate, listen-only, through GVRET's own commands (rc1 firmware 0.1.3 implements them, classic + FD verified with desktop SavvyCAN on 2026-10-28) |
| 6 | **Main window trace** | Live frame list with CAN FD (64-byte data, BRS/ESI columns), frame counter, **dropped-frames counter**; ring-buffer frame store and an index list for the filtered view (fixes M-series), so it never stalls on a full list |
| 7 | **Logging (download)** | Owner's MVP choice 2026-10-28: File > Start Continuous Logging starts at once; the rows are collected in the page as Blobs, outside the wasm heap (the browser keeps them; Chrome pages big totals to disk); Cease Continuous Logging starts **one normal download** of the CSV, named by the start time (`SavvyCAN_YYYY-MM-DD_HH-MM-SS.csv`), or by a name asked at stop (File > Choose the Log's Name When Logging Stops...). The LOGGING label shows size and frames and that a crash loses the log (accepted); closing the tab while logging asks first. Same in every browser. Format: SavvyCAN's native GVRET CSV, FD rows included. Writing to disk while logging (File System Access, commits every 3 s, a remembered folder; Firefox streaming download through a service worker) is on branch **`disklog-live`** (complete and tested there, = `main` 2d52b34), not in `main` |
| 8 | **Theme switch** | Light (SavvyCAN's normal) / dark, remembered between visits |
| 9 | **Only stage-1 windows** | Every menu and window not in stage 1 hidden (not broken); they come back stage by stage |
| 10 | **Settings kept** | Connection, theme and log settings remembered in the browser (whether `QSettings` persists in wasm: to check) |
| 11 | **About / licence** | GPL notice, SavvyCAN's and QCustomPlot's credits, the source link once published |

**Tests:**
- **Without hardware:** a fake GVRET device (resolve-can's `test/hil/gvret_fake.py`) and unit tests for the
  Web Serial stand-in and the parsers.
- **On the rig:** rc1 with the Kvaser as the peer, classic and CAN FD. Every frame the Kvaser sends must appear in
  the trace and in the log file. Done: `tests/web/run.sh --rig` (`tests/web/rig/README.md`): the real rc1 behind the
  suite's Web Serial mock through a bridge to its tty, the Kvaser Leaf v3 sending known frames; connect, CAN FD, log,
  auto-connect, a real unplug, full rate, graphs and RE tools passed 2026-10-29 (8a5145d).
- **Where:** browser tests in `tests/web` (`run.sh`: the fake rc1 (`fake/rc1.js`), the app in headless Chromium,
  the logging module alone in Chromium and Firefox; `--long`, `--large`, `--screenshots` opt-in), desktop C++ tests in
  `tests/desktop` (`run.sh plain|address|thread`, through `heavy.sh`); the smoke test is `scripts/smoke-wasm.sh`
  (`tests/web`'s smoke spec, also in CI). Builds: CMake only (`scripts/build-*.sh`; `SavvyCAN.pro` is upstream's, unused).
- **Logging:** `tests/web` download and logging specs: the download's bytes equal SavvyCAN's own rows and load in the
  desktop SavvyCAN's parser (`nativecsv_tool`, `tests/desktop`), Chromium and Firefox; the app with the fake rc1 (every
  frame sent is in the download); a multi-GB log (`run.sh --large`, through `heavy.sh`). Writing to disk while logging,
  and its tests, are on branch `disklog-live`.
  Measured 2026-10-28 (headless, rows copied out of a fixed "wasm heap" buffer, 3G `heavy.sh` slice): page JS heap
  1 MB and wasm heap flat throughout; collecting at ~520-590 MB/s.
  - **Chromium:** 2, 3, 4, 6 and 8 GB logs downloaded byte-exact (SHA-256); its blob storage holds ~2 GB in RAM
    (browser PSS peak 2.2-2.6 GB) and pages the rest into the profile's `blob_storage` on disk; 8 GB downloaded in
    53 s. One of three 4 GB runs ended with the download "canceled" (not seen again in 7 later runs up to 8 GB).
  - **Firefox:** the log stays in RAM (~1.1x its size while logging) and the download roughly doubles it: 0.5 GB
    fine (peak 1.4 GB); 1 GB was killed by the 3G slice at the download. Firefox's limit is the PC's free RAM / 2.
- **Sanitizers:** AddressSanitizer and ThreadSanitizer runs of the desktop build of the same tree.

## Stage 2: graphs (started 2026-10-29, owner)

Switched on so far (`enabledfeatures.h`): **Graphs** and, brought forward from stage 7, **LoadLog**.

| What | How |
| --- | --- |
| RE Tools > New Graphing Window | SavvyCAN's graphing window. In the browser a tab of the main window ("Tabs instead of windows", 2026-10-30; before: a framed dialog) |
| Live graphs | A graph of a frame ID grows as frames arrive and **follows the newest data** by default (View > Follow End of Graph in the graph window, as SavvyCAN has it, now on from the start). While following, the value axis grows to take in new values (never shrinks) |
| A log file from the computer | File > Load Log File opens the browser's own file picker (Chrome: `showOpenFilePicker`); the file type is detected from the contents (SavvyCAN's autodetect: GVRET CSV, candump, PCAN, Vector ASC/BLF, ...). SavvyCAN's own GVRET CSV is parsed straight from the bytes the browser hands over (the leaner loader, below); other formats go to the in-memory file system for SavvyCAN's loaders and are deleted after. **GVRET CSV up to 1000 MB** (~14 M frames: 27-36 s, 0.8 GB of the page's memory after, 2.1 GB at the peak); **other formats up to 200 MB** (SavvyCAN's loaders: a 1 M-frame candump log, 46 MB, 18 s and 254 MB at the peak) |
| Time axis | In the app's time style (File > Preferences: seconds by default since 2026-12-13, or microseconds, milliseconds, clock) |
| **Bounded graph storage** (G6) | A graph's points live once, in the plot's own container (no `GraphParams` x/y copy, no copy of the matching frames). **Cap: 400 000 points a graph, 6.4 MB** (16 bytes a point; the container is allocated once at 412 500 points, 6.6 MB, so it never grows after the first fold). The newest **200 000 samples are kept exactly** (a 100 Hz signal: 33 min; rc1's full 8 000 frames/s on one ID: 25 s); older ones are folded, 50 000 at a time, into a **min/max envelope** of at most 150 000 points: two per bucket, at the bucket's first and last time, carrying its smallest and largest value in the order they came, so the buckets tile the time axis and the session's first and last time and every extreme stay. When the envelope is full, neighbouring buckets merge (buckets of 4, 8, 16, ... samples). A 10-hour session of a 100 Hz signal: buckets of 64 samples (0.64 s), finer than a pixel when the whole session is on screen. Live updates stay O(new points): a fold copies at most the cap once per 50 000 new samples. `re/graphingwindow.cpp` `boundGraph()` |
| Min/max envelope on screen (G8) | QCustomPlot's adaptive sampling (on, as QCustomPlot's default; now set explicitly) draws each pixel column's min and max once a graph has 2 or more points per pixel (`QCPGraph::getOptimizedLineData`); with the stored envelope that picture is exact for the whole session. Zoomed into a folded part you see its envelope (extremes at most one bucket off in time), not the samples; Save Spreadsheet writes what is stored (envelope rows there) |
| Other graph fixes | Value-table brackets bounded to the newest 500 a graph (G5); Follow End of Graph follows the newest point of any graph, not the last graph's (G9); frames not yet announced to the windows are left to the next tick (a graph made on a live bus had its newest frames twice, and every open graph took a loaded file twice); remote/error frames not graphed live (as from the trace); a window made before its frames came scales to them; Reset View from the plot's data; the graph window's menu bar shows its menus in the browser (at its 20 px everything went into "»") |
| CAN FD bit picker | Add New Graph's bit grid covers the frame: 8, 16, 32 or 64 bytes (CANDataGrid's layouts), from the ID's newest frame in the trace (the last 100 000 frames), the Frame Length field, the ID's DBC message and the bits picked, whichever is longest; never less than SavvyCAN's 8. Start bit 0..511, length 1..64 (as before; `processIntegerSignal` reads up to bit 511). The grid's text is sized by its cells (unchanged at 8 bytes) |
| Colours | Default line light grey in dark; random line colours (Add New Graph, the trace's "Add to graph") from the light half in dark; the colour swatches' "CHANGE" black or white by the colour; the selected graph's pen, the position text "X: Y:" and the tracer themed; the bit grid in dark (dark empty cells, light set bits, grey outlines, text by cell colour) |
| Owner's other changes | No View menu (the theme is in File > Preferences > Theme); no "Press F1 on any screen for help" (the help pages aren't in this build) |

Measured (headless Chromium, `graph.spec`, 2026-10-29): two live graphs of one ID at 8 000 frames/s for 75 s (614 000 samples each, 1.5x the cap, the envelope halved once to buckets of 8): at most 370 000 points stored each; the wasm heap in use level from the first fold on (47.2 -> at most 47.4 MB over the last 40 s, with the trace set to 100 000 frames), memory 86 MB. A 600 000-frame log (600 s at 1 ms) graphed: 300 000 points (100 000 envelope, buckets of 8), the heap in use +6.3 MB for the graph (its container; before: 32 bytes a point plus a copy of every matching frame, ~40 MB here). Zoomed out over the whole session a sawtooth is the full band; zoomed into the folded part it is still the sawtooth at 1 ms buckets (`results/graph-bounded-*.png`).

Left for later: files larger than memory (over ~1 GB of CSV): graphing straight from the file (only the graphed signals kept), not loading every frame. Decoding off the UI thread and replotting at most at the screen rate (G7).

Tests: `tests/web` smoke spec (in CI) loads a GVRET CSV through the file picker and graphs it (every frame, every point); `graph.spec` graphs a live Leaf bus (grows, follows, value axis takes in 0..255), a live graph past its cap (bounded, whole session kept, heap level), a 600 000-frame log (bounded, whole file, heap), and CAN FD signals past byte 8 (the test hook and the Add New Graph dialog with its 64-byte grid, light and dark).

## Stage 3: DBC (switched on 2026-10-30)

`enabledfeatures.h`: **DBC** and **SignalViewer** on. SavvyCAN's DBC windows as they are, with CAN FD and the dark theme.

| What | How |
| --- | --- |
| File > DBC File Manager | SavvyCAN's table (file, associated bus, matching criteria, label filters; Create new DBC, Load, Remove, Move Up/Down, Save, Edit). In the browser **Load** opens the browser's file picker (as File > Load Log File; `.dbc`, Tesla `.json`, the "secret" `.csv`, by extension); the file lives in the page's in-memory file system (`/dbc/<n>/<name>`). **Save** writes it there and hands it to the browser (a download, or Chrome's save picker), named as the file. **Remembered for the next visit**: SavvyCAN's `DBC/*` settings plus the file itself (`DBC/Content_<i>`, base64, in the page's `localStorage`), up to 1 MB a file; what was last loaded or saved, not unsaved edits (as the desktop reloads the file from disk) |
| DBC editors | Main editor (tree of nodes, messages, signals), message, signal, node, node rebase/duplicate editors: tabs in the browser ("Tabs instead of windows"; before 2026-10-30 framed dialogs). Message editor: length up to 64, CAN FD and BRS (QT6WIP's); colour pickers start from the colour shown, Cancel changes nothing (it set black). Signal editor: the 64-byte bit grid of an FD message; numbers up to 64 bits long (a text signal up to the frame); bits past the message or the grid no longer written past its 64-byte arrays; the grid's signal names cleared per message (a right click on a stale name made the current signal null) |
| Interpret Frames | The trace's decoded rows (`<Message>`, comment, `Name: value unit`), FD frames included. Multiplexed signals as SavvyCAN (the multiplexor, then the children its value selects; the next signal now starts on its own line) |
| Graphs by signal name | Add New Graph > "Graph a DBC Signal" (node, message, signal, Copy Signal Parameters) and the trace's right-click "Add to a new / latest graphing window" over a decoded line: the graph follows the DBC signal (scale, offset, float types). A right click below a cell's text no longer reads past its lines |
| RE Tools > Signal Viewer | The newest value of each signal added (node, message, signal; Save/Load/Append View as SavvyCAN's `.sdf`, in the browser through the file picker and a download). Fixed: it went over the new frames by index, which skipped every update once the trace's ring was full and showed nothing after a file was loaded; now each tick goes from the newest frame back until every signal has its value, and a signal shows its newest value as soon as it is added |
| File > Save Decoded Frames (+ CSV) | SavvyCAN's text and CSV output (CSV cells "Name: value unit", as SavvyCAN), the frames read from the trace one at a time (was a copy of the whole trace first); in the browser a download (`SavvyCAN_decoded.txt` / `.csv`) |
| Preferences | DBC Settings (label DBC messages by default, ignore DBC message colours) and the decoded CSV's absolute time, shown again |
| Colours | A message's own `GenMsgBackgroundColor` is kept in both themes, with black or white text, whichever reads on it; its own text colour is kept where it reads (contrast 3:1), else the theme's. No colour of its own, or the file's default being SavvyCAN's white/black (what SavvyCAN writes; it painted every decoded row white in dark), is the theme's rows. New files and saves write white/black as the default (was the palette of the moment). Signal editor grid: each signal's name and bit numbers black or white by its colour (black on the list's dark blues could not be read) |

CAN FD and decoding fixes (`utility.h`, `dbc/dbc_classes.cpp`):
- One decoder (`DBC_SIGNAL::decode`) for the trace's text, the graphs and the multiplexors (SavvyCAN had three, each with
  its own length check). The length check is the signal's real last byte (`Utility::signalLastByte`): for Motorola
  SavvyCAN used `(start + size) / 8`, so a Motorola signal in a frame's last byte (start bit 63, 8 bits) "didn't fit"
  in the graphs (they then fell back to raw bits). Any start bit of a 64-byte frame (0..511); a size over 64 is taken as
  64 (`1 << 64` was undefined).
- 64-bit signals: integer signals with integer factor and offset are shown in integers (through a double a 64-bit value
  lost its low digits); an unsigned 64-bit signal is shown unsigned; value descriptions are 64-bit (an `int` cut them
  off) and looked up by the **raw** value, as DBC files define them (SavvyCAN looked up the scaled value in the trace and
  the raw one in graphs).
- Floats: single and double in the signal's byte order everywhere (the graphs' path read every double as Motorola).
- A frame too short for a signal: not decoded (was 0 in some paths).
- DBC files: numbers saved with 15 significant digits (6 changed factors such as 1/8192 and limits on every save).

Crash and memory fixes (`dbc/dbchandler.cpp`): signals and messages are deleted (`free()` of `new`'d objects before;
messages and their signals were never freed when a file was removed); a removed signal leaves its multiplexor's list;
**W4**: `DBCFile`'s copy constructor (shared message pointers, copied nodes) removed, nothing copies a file;
`loadDBCFile` returns nullptr on failure (it returned the previously loaded file, so a missing remembered file took
the next file's settings); a file's bus association initialised; the loader yields every 100 lines (it processed the
events on every line after the 100th, which in the browser suspends to the page each time). Windows that keep
`DBC_SIGNAL` pointers (graphs, Signal Viewer) are told when signals, messages or files are removed
(`DBCHandler::signalsRemoved`) and drop the ones that are gone (`isLiveSignal`, by address): a graph goes on with the
same bits, scale and offset, the Signal Viewer removes the row.

Limits: as SavvyCAN, a message is found by its ID number (an 11-bit and a 29-bit ID of the same value are one message),
and by frame ID only (not by CAN FD or not). A DBC over 1 MB isn't remembered between visits in the browser (load it
again), nor a Tesla JSON or "secret" CSV signal file (SavvyCAN gives those no file name; a failed one no longer leaves a
blank file behind, which put the manager's rows out of step with the files). The CSV of Save Decoded Frames puts "Name: value unit" in each cell and doesn't quote (as SavvyCAN). The
Signal Viewer matches messages by exact ID (not J1939/GMLAN matching, as SavvyCAN); when a signal is added or a file
loaded it searches the newest million frames for its value.

Measured (headless Chromium, `dbc.spec`, 2026-10-30): a DBC of 1 000 messages and 16 000 signals (0.76 MB) loads
in 2.7 s through the File Manager (4.5-4.8 s before the loader's events were limited to every 100 ms: each call waits
on the page in the browser); 200 decoded trace rows in 25 ms; on 100 000 frames of 50 of its messages Save Decoded
Frames takes 4.4 s (31 MB of text) and the CSV 6.1 s (61 MB: a column per signal of every message seen, on every row),
the page's heap in use 23 MB before, 123 MB after both (malloc's peak 157 MB). The CSV of the same log over all 1 000
messages would be ~800 MB (rows x 16 000 columns): in the browser the file is made in memory first; that run came out as an empty
file. A write that fails now stops with a message (this path is not covered by a test yet).

Tests: `tests/web` `dbc.spec` with `tests/web/fixtures/stage3_test.dbc` (our own DBC: the Leaf IDs of the fake's
`leaf` traffic with Intel/Motorola, signed, scaled, value-described, multiplexed signals and message colours; CAN FD
messages of 12 and 64 bytes, an extended 64-byte one, signals past bit 63, 64-bit signed and unsigned, float and double):
the DBC loaded through the File Manager's file picker; a log of every message: each decoded value in the trace equals
a decoder written in the test from the DBC rules (713 values); row colours light and dark; Save Decoded Frames (text and
CSV) downloads, every value checked; graphs by signal name (Add New Graph, the trace's "Add to a new graphing window")
equal the decoded values point for point; Signal Viewer live on the Leaf bus and on CAN FD traffic, each value = the
newest frame; the editors on the 64-byte message; Save (download), Remove, Load the saved file back: the same DBC;
remembered after a reload; a 1 000-message DBC and 100 000 frames (times). Pictures `results/dbc-*.png`, light and dark.
`tests/desktop` `tst_dbc`: bit numbering, the fixture's signals decoded (FD, 64-bit, floats, value descriptions,
multiplexing), save and load back, removals (ASan clean).

## Stage 4: reverse-engineering tools (all ten on since 2026-10-30)

Every window of SavvyCAN's RE Tools menu that stage 4 covers is on: Frame Data Analysis and Temporal Graph (brought
forward on 2026-10-29), the live tools (Sniffer, Flow View, Range State, Single/Multi State) and the file-based tools
(Capture Bisector, File Comparison, DBC Comparison, Frame Search), on the desktop and in the browser, with CAN FD and
the dark theme. The live and file-based tools were built on branches of their own (`stage4-live`, `stage4-files`) and
merged with stage 3 on `stage34` (2026-10-30).

### Frame Data Analysis (switched on 2026-10-29)

RE Tools > Frame Data Analysis ("the heatmap tool", owner 2026-10-29: brought forward from stage 4), working with CAN FD.

| What | How |
| --- | --- |
| The window | SavvyCAN's: the ID list, the details tree (lengths, intervals, per byte changed bits, range, value histogram; Bitfield Histogram; Bitchange Heatmap; J1939/GMLAN for 29-bit IDs), the bit-change **heatmap**, the bit histogram, the interval histogram and a graph per byte. In the browser a tab filling the page ("Tabs instead of windows"; as a framed dialog before 2026-10-30 it opened at the .ui's 1142 x 651: SavvyCAN's remembered-size default 794 x 694 is too narrow for a 64-byte heatmap) |
| CAN FD (fix W1) | Every per-byte and per-bit table holds 64 bytes / 512 bits (SavvyCAN's `minData[8]`, `dataHistogram[256][8]`, `bitfieldHistogram[64]`, `bitFlipHeat[64]`, ... overflowed on frames over 8 bytes); the heatmap grid as large as the longest frame (`CANDataGrid` 8x8, 16x8, 16x16 or 32x16 bits); a byte graph for every byte (8 for classic as SavvyCAN, up to 64 in a scroll area); the bit histogram over every bit. Also fixed: a byte's reference is the first frame that has it (an ID with longer and shorter frames read uninitialised bytes), "Data Length" no longer "8 to 64", the bit histogram drew every bit twice |
| Live | As SavvyCAN: an ID is analysed when it is selected (and the first one when the window opens); new IDs join the list as frames come (from the trace's newest frames, so the ring-buffer trace works; every new ID of a tick, SavvyCAN stopped at the selected one). Select the ID again for the newer frames. Memory: the window keeps the ID set and the last analysis only |
| Large captures | No copy of the ID's frames (their rows, 8 bytes each, during the analysis); byte graphs of at most 8 000 points (past 4 000 frames each pair is a run's min and max); one analysis as the window opens (was two). 30 000 64-byte frames of one ID: 0.56 s in headless Chromium (2026-10-29), the UI waits that long |
| Save details to file | In the browser the text goes to the browser as a download (`FrameDetails.txt`) |
| Colours | Byte graph colours per theme (light: SavvyCAN's; dark: lighter, light grey for black); plots themed; heatmap bit numbers dark or light by the cell's colour (black text on the black "no change" cells could not be read) |
| Bit grid | `candatagrid.cpp/.h` taken unchanged from branch `graph-bounds` (c15934c: FD text sizes, dark theme, buffers cleared past the frame), plus the heatmap's text colour (only in `HEAT_VIEW`) |

Limits: like SavvyCAN, an ID is one number (an 11-bit and a 29-bit ID of the same value are one entry); the
analysis is a pass over the whole trace on the UI thread (a few 100 ms per million frames, more for big FD IDs);
Save details re-analyses every ID; the heatmap grid of a 12/20/24/48-byte ID shows the unused bits of the next size.

Tests: `tests/web` `frameinfo.spec`: a log of classic, 12-byte FD and 64-byte FD (29-bit, BRS) frames with known bit
patterns (byte 40 bit 3 toggling every frame, byte 63 constant, ...): the heatmap counts, bit histogram and heat
levels of all 512 bits (64 of the classic ID) equal those computed from the frames, grid size, byte graphs, details;
30 000 frames of one FD ID (bounded byte graphs, exact counts, time); live fd-mix traffic (the list fills while the
window is open, analyses equal the trace's frames, twice); Save details to file. Pictures in light and dark.

### Temporal Graph (switched on 2026-10-29)

Brought forward from stage 4 (owner 2026-10-29): RE Tools > Temporal Graph, which IDs appear when.

| What | How |
| --- | --- |
| The crash | SavvyCAN's map was ID range / 30 x seconds x 4 cells, sized in `int` in QCustomPlot (G1, G2): 20 000 frames of J1939-style 29-bit IDs over 60 s ask for 1.6 G cells and the page aborts ("Aborted()", measured on the unchanged window 2026-10-29); plus a circle per frame redrawn on every pan and zoom (G3), and no live update (G4) |
| The map | `TemporalDensity` (`re/temporalgraphwindow.h`): frame counts per (time column, ID). At most **512 columns**, each a power of two µs wide; the width doubles as the capture grows (columns added in pairs), so 10 s and 10 h both fit. **One row per distinct ID** (11-bit and 29-bit apart, in ID order, labelled in hex), at most 2048 rows; frames of further IDs are counted and named in the summary line, not drawn. About 2 KB of counts per ID plus the map's cells (12 bytes each): ~0.25 MB for 30 IDs, whatever the number of frames |
| Drawing | One `QCPColorMap` of the counts (log colour scale, empty cells transparent), a summary line (IDs, frames, span, column width); no point per frame. One gradient (blue to red) for light and dark; the plot is themed as every plot |
| Live | `framesUpdated(n)` adds the new frames: O(new frames) per GUI tick. New frames are found by the newest frame counted, not by an index (the trace is a ring; a filtered list's tail isn't counted twice). The counts keep the **whole session**, also after the trace's ring has dropped the oldest frames. -1/-2 (cleared, a file loaded, a new set) count the list again, in slices of ~25 ms, so the page keeps running on a big capture; the ">2000 frames, may crash" question is gone. The view shows the whole capture and follows it until the user zooms or pans (R: whole capture again) |
| Browser | A tab of the main window ("Tabs instead of windows"). Time axis in the app's time style |
| QCustomPlot | `QCPColorMapData`: cell count in `size_t` and capped at 2^31, no cell access without an array, `fill()` of any value (it was a `memset` of a double) |
| Limits | The map's resolution is the column width (span / 256..512): zooming in shows wider cells, not finer ones. Over 2048 distinct IDs, the rest are counted, not shown. In overwrite mode with the filtered list (Main/UseFiltered) live counts follow the trace's rows, not the bus |

Tests: `tests/web` `temporal.spec`: a 1-hour log of 600 000 frames (30 IDs: Leaf, J1939-style 29-bit, 11- and
29-bit CAN FD 64 bytes with BRS; one ID only in the second half hour) loaded and the window opened: every ID with its
frame count, the whole hour on the time axis, 0x7E8 from the second half, one plottable, < 1 MB; it opens in
0.4 s with no event-loop gap over 253 ms (the 40 MB file itself loads in ~1.5 s through File > Load Log File since the leaner loader; ~70 s before). Live: a Leaf bus, then 20 s of 64-byte FD at
16 000 frames/s with a 50 000-frame trace ring: every frame counted exactly once across the ring's wraps (323 344
frames, 275 000 of them evicted from the trace), 45 IDs, memory flat (0.35-0.40 MB for counts and map). Pictures in light and dark.
A native harness of the same code (Qt 6.4, offscreen) built the 600 000 frames in 77 ms and counted 1.19 M live frames
across 1.14 M ring evictions exactly.

### Live RE tools (switched on 2026-10-30)

RE Tools > **Sniffer**, **Flow View**, **Range State** and **Single/Multi State**: SavvyCAN's windows and controls,
with CAN FD, the dark theme, bounded memory and live updates on the ring-buffer trace. What they share (no UI, tested
natively): `re/retools.{h,cpp}`.

| Tool | What it does | What changed |
| --- | --- | --- |
| Sniffer (`re/sniffer/`) | Every live ID with its newest bytes; bytes going up green, down red; Notch remembers the bits that changed in the last notch period and no longer colours them; Mute, Fade, Never Expire, View Bits; ID filters; IDs vanish after the expire interval | Frames straight from the connection (`CANConManager::framesReceived`: the trace's ring doesn't matter). CAN FD: every per-ID buffer initialised for 64 bytes (only the first frame's length was: a longer frame later compared uninitialised bytes); times with their seconds. Colours chosen by the theme when drawn (it read the palette once); bit cells in dark: light set, dark clear, grey notched. Rows looked up in a vector (`index()` walked the map per cell). Error frames not listed as IDs, remote frames don't empty an ID's bytes; at most 4096 IDs (more are counted, not shown); a new ID shown while filtering (it was announced in the wrong row order); no null item when filtering an expired ID |
| Flow View | One ID's frames one by one: playback (back, stop, forward, reverse, pause, play, speed, loop), timeline, the byte table (value, reference, seek value, graph on/off, colour), the bit grid (changes against the reference), byte graphs around the current frame, trigger bits (click the grid), Live Mode, Auto Reference, graph by time | The ID's frames kept compactly (`IdFrames`: time, length, payload in rows of the longest frame) and **bounded to the newest 200 000** (was a `QList<CommFrame>` of every frame forever). The graphs hold only the frames around the current one (+-2x the chart range; the view is always +-1x, no zoom), rebuilt when the view leaves them (were all frames in up to 64 graphs, twice; live frames all at one x). Live: new frames by the newest frame taken (not rows count-n). FD: trigger bits past byte 7 (the 64-bit chunks were indexed by byte*8: read past the frame), a longer frame later adds its rows/graphs; the Ref column sets the reference (it set the seek value). No crash with no frames (Stop, Live Mode, the timeline read frame 0 or -1). Byte colours per theme (shared with Frame Data Analysis), the "+" in the theme's colour. Browser: "Save image to file" downloads a PNG |
| Range State | Candidate signals that range smoothly (sensitivity, min/max size, granularity, byte order, signedness, ID filter); a candidate's graph | SavvyCAN's test unchanged (`rangeSignalLooksGood`, line for line, checked against the original natively), 64-bit (`1 << 32` and the values overflowed). One pass over the trace into compact rows per ID (was a full scan and a `reserve()` of the whole trace per ID). FD: start bits up to 511 (packed into 8 bits, they ran into the length). No crash for an ID whose frames left the trace. The event loop every 100 ms while it searches. Line in the theme's colour |
| Single/Multi State | Bits that follow a user action. **Realtime:** "Go to state N" for each state in turn (countdown, hold, wait), Iterations times; **From logged data:** fields with exactly Number of States values | SavvyCAN's window had **no search** (`calculateResults()` empty in both modes) and its state counter ran one past. Now: realtime records each ID's frames per state (after the first quarter of each hold, the time to get there; `StateSampler`: an even spread of at most 2048 frames per ID and state, all within 32 MB); a field of Min..Max bits (Intel numbering) matches when in every state >= 90 % of its frames have one value and the values differ between states. Logged: fields with exactly N values over the trace. Both: only fields whose first and last bits change, smallest first, none containing a match (a toggling bit is reported once). Up to 64 bytes. Status colours lighter in dark |

All four: a tab in the browser ("Tabs instead of windows"); -1/-2 (Clear, a file loaded) rebuild from the list (W2); the ID lists fill
from the trace's newest frames. `testhook_retools.cpp` (own file): `sniffer()`, `flowView()`, `rangeState()`,
`discreteState()` and their actions.

Measured (headless Chromium, the fake rc1, 2026-10-30; `results/flowview-live.json`, `retools-fullrate.json`,
`rangestate.json`, `discretestate.json`):
- **Flow View at full rate:** one ID at 8 000 frames/s for 30 s with a 50 000-frame trace (190 625 frames evicted):
  its cache kept the newest 190 000 (50 000 dropped from its front in eighths), every frame once (consecutive sequence
  numbers), 3.4 MB; timer p95 21-23 ms, max 67-74 ms, nothing lost at rc1. Then 64-byte FD frames of the same ID:
  184 000 kept, 14.6 MB (the bound is 200 000 x (64 + 9) bytes).
- **All four open at full rate** (Sniffer, Flow View in Live Mode, Range State, a realtime Single/Multi State run;
  50 000-frame trace), four runs: classic 8 000/s for 20 s: nothing lost, timer p95 28-39 ms, max 88-138 ms, heap in
  use 33.4 -> 36.7 MB; FD64 6 900/s for 20 s: nothing lost, p95 48-58 ms, max 106-130 ms, heap 41.9 -> 51.2 MB (the
  realtime recording 3.9 MB, Flow View's cache 2.4 MB). The sniffer saw every frame once. The trace alone (no tool
  open) measured 32-55 ms p95 for FD64 from run to run on the rig (other jobs share the PC); Flow View in Live Mode on
  a 64-byte ID adds the most (64 graphs, the 512-bit grid and the table redrawn 4 times a second): the grid's bit
  numbers are now laid out once (`QStaticText`, `candatagrid.cpp`), its paint 3.4 -> 1.4 ms natively (the picture the
  same). The spec bounds p95 at 100 ms; stalls (max < 1 s) and losses are the limits that hold.
- **Range State** (1 000 frames per ID): 16-bit at every start bit of a 64-byte ID, 4 kinds (2 048 tests): 92 ms;
  3 classic IDs, 8..16 bits at every start bit, 4 kinds (20 736 tests): 315 ms; no event-loop gap over 200 ms.
- **Single/Multi State:** realtime, 2 states x 3 iterations of 1 s on the `re` traffic: exactly the three planted
  fields (0x120 bits 19 and 26, FD bit 270), 1 684 frames recorded (62 KB), the search 3 ms; 3 states: exactly bits
  26-27.

Tests: `tests/web` `sniffer`, `flowview`, `rangestate`, `discretestate`, `retools-fullrate` specs (the fake's new `re`
traffic: a counter, a constant, a toggled "state" bit and a 2-bit state field, a triangle signal, random bytes, the same
in a 29-bit 64-byte FD frame); each tool's results against what was sent (Range State and logged Single/Multi State
against reference implementations in `lib/retools-ref.mjs`, SavvyCAN's processSignal written out); pictures light and
dark. `tests/desktop` `tst_retools` (11 tests, also ASan/UBSan): new frames across ring wraps, the bounded rows, Range
State's test equal to SavvyCAN's original on random walks, the discrete searches, the sampler's budget, the sniffer
item with lengths 8 <-> 64.

Limits: like SavvyCAN, an ID is one number in Sniffer, Flow View and Range State (an 11-bit and a 29-bit ID of the
same value are one entry; Single/Multi State keeps them apart). Flow View keeps the newest 200 000 frames of its ID
(25 s of one ID at rc1's full rate; 33 min at 100 Hz). Range State's search is SavvyCAN's: O(sizes x start bits x
kinds x frames) on the UI thread, with the event loop every 100 ms (the window waits; a 64-byte ID at granularity 1
takes seconds). Single/Multi State realtime uses Min/Max Bits too (SavvyCAN greys them out there; they keep their
values, 1..8); a field can't be over 8 bits (the spin boxes' limit); a slow counter whose bits happen to stay
constant through each held state and differ between states matches too (16 such fields from the sequence numbers of
`classic-full`, where nothing followed a state): more iterations or a different toggle time tell them apart. The
sniffer keeps at most 4096 IDs. Flow View's time axis is in µs or seconds (SavvyCAN's setting), not the app's time
style.

### File-based RE tools (switched on 2026-10-30)

RE Tools > **Capture Bisector**, **File Comparison**, **DBC Comparison** and **Frame Search**, SavvyCAN's windows, on the
desktop and in the browser, with CAN FD. Their logic is in `re/filetools.{h,cpp}` (apart from the windows, so
`tests/desktop` `tst_filetools` runs it, also under ASan/UBSan).

| What | How |
| --- | --- |
| Browser | Tabs of the main window ("Tabs instead of windows"). Saved files are downloads: the bisector's split as SavvyCAN's GVRET CSV (`BisectedFrames.csv`, what Load Log File and SavvyCAN read; no format choice in the browser), the comparisons' details as `FileComparison.txt` / `DBCComparison.txt` |
| Capture Bisector | SavvyCAN's splits (frame number, percentage, ID range, bus; lower/upper part). The split is kept in a compact `FrameStore` (36 bytes a classic frame, 92 a 64-byte FD one; SavvyCAN's `QVector<CommFrame>`: ~100-160 in the browser); one pass over the trace in slices under one lock each (SavvyCAN read each row up to three times). The ID lists from a set in one pass (SavvyCAN looked each frame's ID up in a list: frames x IDs) and kept up to date: a loaded file (-1) refreshes them as -2 does, new live frames add their IDs and the count. **Replace main list** moves the split into the trace and tells every window (`framesUpdated(-2)`, as Crop Log; SavvyCAN told none: W2); the split is then empty (moved, not copied) |
| File Comparison | Both sides through the window's own buttons: in the browser the browser's file picker (`QFileDialog::getOpenFileContent`) and File > Load Log File's type detection and limits (GVRET CSV up to 1000 MB, others 200 MB), through one small shared helper `FrameFileIO::loadLogData` (GVRET CSV parsed in place into a store; other formats via SavvyCAN's loaders from a temporary file). **Each file is summarised as it loads and its frames dropped** (chunk by chunk): per ID the values seen per byte and the bits ever set for all 64 bytes (~2.1 KB an ID) and the DBC signals' values; SavvyCAN kept every frame of both files and its `int values[8][256]` / 64-bit bitmap overflowed on FD frames. Side 2 still takes more files until Clear Frames. The tree as SavvyCAN's, a byte node per byte of the longest frame; no tree items made that aren't shown (SavvyCAN leaked 256 per byte per comparison) |
| DBC Comparison | Its own two DBC files (in the browser: the picker, a temporary file for SavvyCAN's DBC loader, deleted after; not the DBC File Manager's DBCs). Fixed: the loop over the second DBC's signals ran on the message index (`for (int j = 0; i < ...; i++)`: skipped messages, read past the list); unchanged signals' tree items leaked; the DBCs leaked at close. A DBC is put in place only once loaded whole (a second pick while the first was still loading compared half a file) |
| Frame Search | Signals anywhere in a 64-byte frame (start bit 0..511, 1..64 bits; SavvyCAN let the length go to 512, past `processIntegerSignal`'s 64), the bit grid as large as the frames (8/16/32/64 bytes: the ID's frames, the length filter, the bits picked), a value as decimal, `0x` hex or `0b` binary (integers compared exactly as bits, also 64-bit and a signed signal's pattern), only frames that hold the whole signal match a value (SavvyCAN read a too-short frame as 0, and frames not covering the start bit matched any value). Matches stay valid while new frames only add to the trace (they were cleared on every GUI tick), cleared when the trace's ring drops frames, on a load, clear or filter change. Searches the trace in slices |
| Large captures | Every pass yields to the page at most every 100 ms (`FrameFileIO::keepUiAlive`) |

Measured (headless Chromium, `retools-big.spec`, 2026-10-30) on the 1-hour log of 600 000 frames (40 MB, 30 IDs, FD 64):
bisector opens in 0.3 s, a 50 % split 51 ms (300 000 frames: 12.8 MB in the store, the heap +14.4 MB), frame search
83 ms (468 matches); file comparison of the log and a variant: each 600 000-frame file through the picker 0.56-0.64 s,
the comparison 5 ms, the two summaries 131 KB, the heap +2.8 MB after both files (not 2 x 600 000 frames); the page's
event loop never paused more than 210 ms (0 ms for the bisector and the search). DBC Comparison: 1000 messages each
side compared in < 1 s, but **SavvyCAN's DBC loader takes ~10 s for a 3000-line DBC in the browser** (it runs the event
loop every 100 lines; measured before the merge with stage 3, whose loader runs the events at most every 100 ms: a
1 000-message DBC then loads in 2.7 s through the File Manager).

Limits: like SavvyCAN an ID is one number (11- and 29-bit of the same value are one ID) in all four; the bisector
splits by frame number/percentage, not by a time typed in (as SavvyCAN; the frames are in time order); the file
comparison keeps up to 10 000 distinct values per DBC signal and ID (then notes it), and a DBC loaded after the files
applies from the next file loaded; the bisector's Save in the browser is GVRET CSV only. Frame Search's DBC signal
group lists the DBC File Manager's files (stage 3): filled again when a DBC is loaded or removed while the window is
open and each time it is shown (`DBCHandler::filesChanged`, added with the merge; Signal Viewer follows it too: SavvyCAN
filled both lists only when the window was made).

Tests: `tests/web` `bisect.spec` (a frame only in a 1 s window found by halves, Replace, percentage, ID, bus; the saved
split read back), `filecompare.spec` (two logs differing in known IDs/bytes/bits incl. byte 40 and bit 511 of FD frames,
a candump log added, unique to side 1, save, clear), `dbccompare.spec` (known node/message/signal differences, an FD
signal at byte 63; 1000 messages), `search.spec` (byte 40 hex, a Motorola pattern ending at bit 511, short frames, scale,
any change, Tx/length; row for row; Next/Previous select the trace's rows), `retools-big.spec` (above); pictures light
and dark (`results/{bisect,filecompare,dbccompare,search}-{light,dark}.png`). `tests/desktop` `tst_filetools`: the same
logic natively (bisect rules, FD summaries and tree, the DBC tree from two DBC files, search values/patterns/fit,
`loadLogData`), plain and ASan/UBSan.

### Stage 3 and 4 together (merged 2026-10-30)

What only shows with both stages on, and what the merge changed:
- **Frame Search's DBC signals** (*Search a DBC Signal*) list the DBC File Manager's files now that stage 3 is on. SavvyCAN
  filled the node box only when the window was made, so a DBC loaded later never showed in it (nor in Signal Viewer's):
  `DBCHandler::filesChanged` (a file loaded, created or moved) refills both, Frame Search also each time it is shown,
  keeping the node, message and signal picked. `search.spec`: the boxes fill while the window is open, Copy Signal
  Parameters (a Motorola signal with an offset; an Intel word at byte 40 of a 64-byte FD frame), a physical value found
  row for row.
- **A DBC loaded while the live tools run** (`combined.spec`): Sniffer and Flow View in Live Mode keep following the
  bus, the trace decodes the DBC's messages exactly, the open Signal Viewer lists the new DBC.
- **Dark theme, every window** (`combined.spec`): the DBC File Manager and editor, Signal Viewer, the eight RE tools,
  Frame Data Analysis and Temporal Graph opened in dark: none adds a light background (0.0-0.3 % near-white pixels;
  mean luminance 48-90, Temporal Graph 121 from its heat colours).
- `candatagrid.cpp` has both branches' changes: stage 3's signal text colours (black or white on each signal's colour)
  and stage 4-live's bit numbers laid out once (`QStaticText`).
- `tst_filetools` no longer needs LSan suppressions for `DBCFile` (stage 3 frees DBC files): clean under ASan.
- **Qt 6.12 with the accessibility layer on** (every browser test; a screen reader user): choosing RE Tools > Frame
  Search while its window is open (`show()` + `raise()`, SavvyCAN's code) and then clicking in it hangs the page
  (the page busy in Qt's code; without the accessibility layer it works). The specs open each window once and drive a
  window that is under another through the test hook. docs/TESTING.md "Known issues".
- **Real rc1** (rig, 2026-10-30, rc1 firmware 0.1.4, CAN FD 500k/2M; `tests/web/rig` `dbc` and `retools` specs, the
  peer's new `dbc` and `re` patterns): Interpret Frames decodes all 1 200 frames of the DBC's messages (2 850 signal
  values) as the DBC says; Signal Viewer live and at the newest value; Sniffer every ID with its newest bytes and every
  frame counted; Flow View every frame of an ID byte for byte; Range State exactly SavvyCAN's candidates with the
  planted triangles; Single/Multi State realtime finds exactly the bits the peer toggled on the window's cue (17 s
  run); Frame Search a value at the known frames. Everything else on the rig passed again on the merge.

## Done: logs longer than 71.6 minutes (2026-10-29, Next item 1)

GVRET sends a frame's time as 32-bit µs, so 2^32 µs (71.6 min) after the device's clock started the times began
again near 0 (upstream SavvyCAN with any GVRET device). Fixed in the app only; the GVRET protocol and rc1's firmware
are unchanged, so rc1 stays usable with standard SavvyCAN. Goal: whole CCS charging sessions (hours).

| What | How |
| --- | --- |
| 64-bit device time | `GVRetSerial::unwrapDeviceTime()`, one per connection (one device clock for all its buses), classic and FD frames and the time sync answer: the session's first device time is the anchor; with the host's monotonic clock since then the app knows roughly where the device clock is now and takes the raw time as the 64-bit time nearest to that (within half the 32-bit range, ±35.8 min). So a time far below the expected one is one more wrap, also after a silent bus of any length; a frame a little older stays a little older. Reset when a session starts (`deviceConnected`) |
| Time sync in 64 bits | `rebuildLocalTimeBasis()` and `timeBasis` were int32: a device time past 2^31 µs at the sync (36 min) gave times 2^32 µs off. Now 64-bit; without a time sync answer the frames keep the device's own (unwrapped) times |
| Log loader | `loadNativeCSVFile` took a time shorter than 4 characters as "no time" and made one up: frames in a log's first millisecond ("0".."999") moved. Any number is now the time; made-up times only for an empty or non-numeric field |
| Tests | `tests/web` `timewrap` spec: the fake's clock 30 s before the wrap (`__rc1.setClock`), a Leaf bus across it: trace (`traceTail` now has `time`), continuous log and a graph in increasing time, spaced exactly as the device stamped them; a CSV with times 0, 523, 999, ... loads with exactly those. `tests/desktop`: `tst_parsers` `gvret_timeWrap`, `gvret_timeSyncBeforeWrap`; `nativecsv_tool shorttimes` |

Seen with the real rc1 on the rig (2026-10-29, 8a5145d, `tests/web/rig` timewrap): 75 min of logging at 100 frames/s
from the Kvaser, 450 000 rows in the download, all in order, none missing; times from 11.7 s to 4 511.6 s (past 2^32 µs
= 4 295.0 s), 10 000 µs apart across the wrap as before it, never going back (steps 0.2-19.9 ms: the peer's timing).
`MQTT_BUS` (not in the browser build) has the same
int32 time basis as upstream's GVRET had.

## Next (owner 2026-10-29)

Done: **a faster, leaner log loader** (branch `fast-loader`, owner's item 1 of 2026-10-29). Measured in headless
Chromium (tests/web `loader.spec`, `results/loader-*.json`), before (main a9c210a) -> after:

| GVRET CSV | Load time | Heap in use after, a frame | Peak while loading (in use / wasm memory) |
| --- | --- | --- | --- |
| 600 000 frames, 41-45 MB | 54 s (18 s without the screen reader layer) -> **1.1-1.3 s** | 1 470 B (130 B without) -> **66 B** | >= 0.89 / 0.97 GB (without: >= 85 MB / 0.27 GB) -> **75 MB / 155 MB** |
| 3 000 000 frames, 207 MB | refused (over 100 MB; would not have fit) -> **5.9-6.3 s** | -> **59 B** (185 MB) | -> **0.34-0.39 GB / 0.5 GB** |
| 14 000 000 frames, 976 MB (`@large`) | -> **27-36 s** | -> **57 B** (0.81 GB) | -> **1.6 GB / 2.1 GB** |

On the 3 M log, Temporal Graph opens in 0.7-1.0 s, a graph of one ID takes 0.5-0.6 s, Frame Data Analysis of the 64-byte
FD ID 2.6-3.1 s (14 M: 2.6-3.2 s, 1.3-2.3 s, 6.4-8.4 s; the heap 0.86 GB with all three). Where it went, and the fixes:
- **The screen reader layer** (on in every browser test; for a real screen reader user too): when a child of the trace's
  table (its scroll bar) is shown, Qt's browser accessibility goes over every child of the table, and Qt's table interface
  makes and keeps an interface for each cell: ~1.3 KB and ~60 µs a frame. The trace, its headers and viewport are plain
  accessible widgets now (`traceAccessible`, `mainwindow.cpp`, browser only): one "Frames" element, no cells.
- **The CSV parser:** `readLine`, `simplified`, `split(',')` and `toInt` per field, ~75 allocations a row (malloc was a
  third of the time natively), and `processEvents` every 100 rows, which in the browser suspends to the page each time
  (Asyncify). Now parsed in place from the bytes (`FrameFileIO::loadNativeCSVData`, the same frames bit for bit as the old
  loader, checked on fuzzed files natively: 2.1 s -> 0.12 s for 600 000 rows), and every loader's `processEvents` at
  most every 100 ms (`FrameFileIO::keepUiAlive`, which also moves the progress dialog, shown after a second).
- **Copies:** the file in the in-memory file system as well as in the heap, a `QVector<CommFrame>` of every frame
  (growing by copying), then the trace's copy. Now the bytes the browser handed over are parsed into a compact staging
  store, which goes into the trace chunk by chunk, each chunk freed as it goes in. Detection reads the first two lines.
- **The frame store:** a `CommFrame` (64 bytes in wasm32) plus its own `QByteArray` payload (32-96 bytes with malloc's
  overhead) a frame. `FrameStore` now keeps compact records (time, ID/type/flags, bus, length, payload inline; 36 bytes a
  classic frame, 92 a 64-byte FD one, `framestore.h`); every reader still gets `CommFrame`s, made on access.
Other formats keep SavvyCAN's loaders (a vector of whole frames, the file system copy), hence their 200 MB limit.

Done: **remember the connection and connect by itself** (branch `autoconnect`, owner's item 2 of 2026-10-29). The
browser saves the connections as soon as one is made or its bus is set (SavvyCAN's own `connections/*` settings,
`ConnectionWindow::saveConnections`, in the page's `localStorage`; on the desktop they are still saved at exit); the
last one stays remembered after Disconnect. As the page opens, once the browser has listed the allowed ports
(`WebSerialHub::listPorts()`, `navigator.serial.getPorts()`), the remembered connection on one of them is made again
without the connection window: LAWICEL with its bus speed, CAN FD and data rate; GVRET with its bus (speed, enable,
listen-only, CAN FD, data rate) set as Save Bus Settings sets it once rc1 has answered. No allowed rc1: nothing
happens (no chooser, no error). File > Preferences > **Connect to the last device when the page opens**
(`Main/SaveRestoreConnections`, upstream's "Save/Restore CAN bus connections"; on by default in the browser).
Tests: `tests/web` autoconnect spec; with the real rc1 on the rig (`rig/autoconnect.spec`, GVRET and LAWICEL with CAN FD,
2026-10-29), through the bridge, not Chrome's own Web Serial (which loses USB serial ports on the rig's Linux).

## Tabs instead of windows (browser; owner 2026-10-30)

**Decision (owner, 2026-10-30), an exception to SW-10's "exactly SavvyCAN's interface" for the browser:** every
non-modal window opens as a tab of the main window, like a browser's tabs. Why: a page has no window manager. All of
SavvyCAN's windows were Qt for WebAssembly windows in one canvas; the main window fills the page, so a click on it
raised it above a graph (or Frame Data Analysis, Temporal Graph, the connection window...) and buried that window,
with no taskbar or window list to get it back (the owner's report: "as soon as I press beside the graph I just added
it disappears"). The desktop build keeps SavvyCAN's separate windows.

- **One place:** `wasm/windowtabs.{h,cpp}` (browser build only; installed by `MainWindow` after its menus are set up).
  An application event filter catches every top-level window when it is shown: a non-modal one (window or dialog)
  moves into the main window as a tab, filling the page below the menu bar row (in a scroll area, for a window larger
  than the page). Windows switched on later get tabs without code of their own.
- **Tabs:** every non-modal window: the graphing windows, Frame Data Analysis, Temporal Graph, the connection window,
  Preferences, Help, and stage 3/4's windows (DBC File Manager and its editors, Signal Viewer, Sniffer, Flow View,
  Range State, Single/Multi State, Bisector, File and DBC Comparison, Frame Search, ...).
- **Still dialogs over the current tab:** modal ones (`exec()`/`open()`: About, Add New Graph, New Connection, file
  questions), message boxes, progress dialogs and Qt's standard dialogs: short questions that block the app anyway.
  They stay in front until closed and fit the page ("Usability fixes").
  A window can opt out with the property `webSavvyCanFloating`.
- **The tab bar** is in the menu bar row, after the menus (the row is 34 px high, the menus' text centred on the
  tabs'). The first tab, "Frames", is the main screen: pinned (always in view when the tool tabs scroll), not closable. A tool's tab has a × (shown on the current
  and the hovered tab): it closes the window as SavvyCAN's close does (`closeEvent`, settings written; a window that
  refuses keeps its tab). Opening an open window from its menu switches to its tab (`MainWindow`'s `show...` slots go
  through `showWindow()` -> `WindowTabs::present()`); the graphing windows, of which SavvyCAN opens a new one each
  time, get numbered tabs ("Graph 2"; tabs are named by the window title, or by its menu entry where the title says less: Graph, Frame Data Analysis, Connection, Preferences). A window the app closes itself loses its tab; shown again, it gets one.
  Escape doesn't close a tab (QDialog's Escape would have).
- **A tab in the background is covered, not hidden** (`QStackedLayout::StackAll`): the windows stay "visible" to Qt, as
  a window behind another one on the desktop. Live graphs keep taking frames, and a window's `showEvent` (Frame Data
  Analysis re-reads its ID list there) doesn't run again on every switch.
- **Look:** Chrome-like: the strip a shade darker than the window colour, the current tab in the window colour joining
  the page below, quieter titles on the others, a hover colour, thin separators, tabs 120-220 px that shrink to 84 px
  with an elided title (full title in the tooltip) before the bar scrolls; an icon per tool and a tab list (⌄), "Usability fixes" below. Colours from the theme's palette.
- **The website's bar shares the row** (`/resolve-can/savvycan`, its texts at the row's right end): the app publishes
  `window.savvycanTopBar` (`height`, `tabTop`, `tabsLeft`, `tabsNatural`) and the event `savvycan-topbar`; the page
  decides which texts fit beside the tabs at their full width, by measured widths (first "Chrome based browser must be
  used" goes, then the source text; the source stays in Help > About, which names the build's commit) and answers
  with `savvycanTopBar.setReserve(px)`, the width its texts take; the tabs stop before them and only shrink once both
  texts are gone.
- **Tests:** `tests/web/specs/tabs.spec.mjs`; the test hook's `tabs()`, `selectTab(i)`, `closeTab(i)`,
  `openWindow(name)`. The hook finds windows through `WindowTabs::windows()`/`isOpen()` (they aren't top-levels any
  more): a window's hook must do the same (not `QApplication::topLevelWidgets()` + `isVisible()`).

## Usability fixes (2026-11-01)

From the usability study of 2026-10-30 (resolve-hil `results/usability/2026-10-30/report.md`, ids B1, M1..M11, m1..m11)
and the owner's reports of 2026-11-01. Browser build only unless said otherwise; the desktop keeps SavvyCAN's behaviour.
Tests: `tests/web/specs/usability.spec.mjs` and the new cases at the end of `tabs.spec.mjs`; pictures in
`tests/web/results/usability/` and `results/tabs/`.

| Id | What changed | Where |
| --- | --- | --- |
| B1 | **First connection** (owner approved the direction; the bigger redesign of the first connection is still a proposal): the New Connection dialog offers CAN Bus Speed, CAN-FD and the CAN-FD data rate for GVRET too (as for LAWICEL, SavvyCAN's own fields), and Create New Connection enables the GVRET bus with them once the device has answered (the path auto-connect already took: `rememberedBus`, `applyRememberedBus`). Frames flow without Enable Bus + Save Bus Settings, which still work as before. Bus Details show the real state: greyed out with "(not connected)", "(waiting for the device...)" or "(setting up the bus...)" in the title until the device's bus is known, no made-up "Speed 33333" | `connections/newconnectiondialog.cpp`, `connectionwindow.cpp` |
| M3 | **Unplug / replug**: a connection that went down while its port was unplugged is made again when Chrome reports the port back (`connect` event -> `WebSerialHub::portsChanged` -> `ConnectionWindow::webSerialPortsChanged`), as auto-connect makes it: same port, the bus as it was (enabled again). While unplugged the status bar says "resolve-can-1 unplugged: waiting for it to be plugged in again..." (orange). Reset Selected Device makes the connection again with its bus as it was (it showed Enable Bus ticked with rc1's bus closed), keeps the row selected and reads Bus Details again | `connectionwindow.cpp` (`resetConnection`), `mainwindow.cpp` `connectionStatusUpdated` |
| polish | The port is shown as **resolve-can-1** (Connected Devices, New Connection's port box); the port's name in settings stays `WebSerial 1209:0001` (`WebSerialHub::displayName`) | `wasm/webserial/webserialport.h` |
| owner | **Modal dialogs stay in front** (owner: "if I click to the side when I am adding a new graph, that window just disappears completely, losing all progress"): Qt's browser windows raised the window clicked, also one a modal dialog blocks, so the dialog went behind the main window (which fills the page). One place: `WindowTabs` raises the active modal dialog again after any press, raise or focus change (`keepModalInFront`); every `exec()`/`open()` dialog is covered (Add New Graph, New Connection, About, file and format questions, message boxes) | `wasm/windowtabs.cpp` |
| M5 + owner | **Modal dialogs fit the page**: capped to the page and moved onto it, the title bar never above it, the keyboard given to it (`fitModal`, every modal dialog). **Graph Settings** has a compact layout in the browser (owner on a MacBook: "the graph settings on my mac is too long"): Name and ID across the top, the bit grid on the left at a size that fits the page (cells 14..24 px), beside it the DBC signal picker and the bit fields in two columns, the line style in one row; the fields and their meaning are SavvyCAN's. Never wider than the page: with a 64-byte frame the grid's cells get smaller (a dialog wider than the page had moved the whole page aside). The rest is in a scroll area; **Cancel** and **Add this graph** are pinned at the bottom, Add this graph the default button (Enter adds the graph). Checked at 1440x800 @2x, 1512x860 @2x, 1280x650, 1280x800, 1024x640 @1.25 and 1024x600, light and dark | `re/newgraphdialog.cpp` `compactLayout` |
| owner | **No menu bar in the graphing window** (owner: "it is possible to right click and get all of that info"): the plot's right-click menu has every entry of Graph, View and Legend, grouped under those names (Legend a submenu, first when the click is on the legend). Keys: + / - zoom (as before), **R** Reset View (new; RESOLVE.md said R before, only Temporal Graph had it). The desktop keeps the menu bar | `re/graphingwindow.cpp` |
| M4 | A graph made before its ID was on the bus: SavvyCAN's placeholder point at time 0 (for an empty graph) is dropped when the first frames come (Reset View started at 0); while following, the view is never narrower than the data, up to a second of it (it kept the first frames' few µs) | `re/graphingwindow.cpp` |
| M1, M2 | **Tab bar at 1280 px**: QTabBar kept its tab sizes and scroll offset until a tab changed, so a bar that grew kept tabs scrolled under the pinned Frames tab while room was free, and painted the old current tab. Now the bar is laid out again (`QTabBar::refresh()`, via `setElideMode`) whenever its width, the tab count, the widths or the current tab change: tabs shrink to 84 px before it scrolls, the offset resets when they fit, and the painted current tab is the shown one after any reflow (the page's reserve changing included) | `wasm/windowtabs.cpp` `layoutBar` |
| M1 (2) | **Nothing next to the pinned Frames tab but whole tabs** (coordinator 2026-11-01: a scrolled bar showed the end of a tab, "ra...", as if it came from under Frames): while the tool tabs scroll, the area they scroll in (left of the arrows at the bar's end, measured) is a whole number of tabs wide, so QTabBar, which scrolls a tab into view by aligning its edge, always starts the first tab in view at Frames' right edge; the mouse wheel over the bar no longer scrolls by pixels: it steps a whole tab, as the arrows (not checked headless: Chromium's synthetic wheel did not reach the bar; the arrows are) | `wasm/windowtabs.cpp` `layoutBar`, `TabStrip::wheelEvent` |
| M10 | **Many tabs**: a small icon per tool (two letters in the tool group's colour: graphs blue, RE tools orange, DBC green, the rest grey), the tab names of the menu entries ("File Comparison", "DBC Comparison", "Capture Bisector", "Range State", "Single/Multi State", "DBC Editor"; "WIndow" typo fixed in the .ui), tabs at least 84 px (as documented), a **tab list** (⌄ at the bar's end: every tab, the current one checked) | `wasm/windowtabs.cpp` |
| m10 | **Keys and mouse on tabs**: Alt+Shift+Right / Left switch tabs, Alt+Shift+W closes the current tool tab, a middle click closes a tab. Chrome keeps Ctrl+Tab, Ctrl+PageUp/Down and **Ctrl+W** for its own tabs: a page can't intercept them (Ctrl+W closes the page; a "leave site?" question on every close was not added: tests and reloads would hit it; logging still asks) | `wasm/windowtabs.cpp` |
| M11 | **Narrow pages** (< 900 px): a notice under the menu row ("SavvyCAN is a desktop tool: it needs a computer's screen..."); when the bar has no room for the pinned tab and another, the tool in front takes the pinned tab's place (the current tab is always in view; the tab list reaches the others) | `wasm/windowtabs.cpp` |
| M7 | **Right panel** in a scroll area with real minimum heights (filter lists, LOGGING's four lines while logging): nothing overlaps at 800 px or 125 %, it scrolls instead. **Logging on every tab**: a red "● LOGGING 120 kB, 3 400 frames: not saved until you stop it" in the status bar (under every tab). LOGGING's colour darker in light / lighter in dark (was 3.5:1) | `mainwindow.cpp` |
| M6 | **Frame Search's matches in its own tab**: a list under the controls (time, ID, length, data; the first 5 000); a click selects the frame in the trace (as Next/Previous), a double click or **Show in Frames** goes to the Frames tab with it selected. Chosen over a split view: one place, works with the tabs as they are, and the matches stay visible while the user steps through them | `re/searchwindow.cpp` |
| m5 | Frame Search: typing an ID ticks its Enable (clearing it unticks) | `re/searchwindow.cpp` |
| M8 | **File > Save Log File / Save Filtered Log File** make a file: the format from SavvyCAN's list (GVRET CSV first, Enter takes it), written by SavvyCAN's writer into the page's file system, handed to the browser (Chrome's save picker or a download) as `SavvyCAN_YYYY-MM-DD_HH-MM-SS.<ext>`, then deleted there. Before, Qt's save dialog asked Chrome's picker for a file it never wrote. Also fixed: candump's save result was dropped (always "failed") | `framefileio.cpp` `saveFrameFile` |
| M9 | The trace's right click **Add to a new / latest graphing window** without a DBC signal under the click: Add New Graph opens with the frame's ID and the byte clicked (start bit = byte x 8, 8 bits, Intel, named "0x55B byte 3"); cancelled, a new window closes again (it left an empty Graph tab and "Cannot find ID ... in DBC file(s)") | `mainwindow.cpp`, `re/graphingwindow.cpp` `addNewGraphPrefilled` |
| m1 | Status bar: "Not connected (Connection > Open Connection Window)", "Connecting to resolve-can-1...", "Connected to 1 bus"; the file text "Waiting for frames" / "Live capture" during a live capture (was "No packets loaded"); no "(X)" (it showed right after a load and meant nothing to users) | `mainwindow.cpp` |
| m3 | Interpret Frames ticked again after a reload when it was (stored, never read back) | `mainwindow.cpp` |
| m4 | The theme switch repaints the menu row and tabs at once | `wasm/windowtabs.cpp` |
| polish | Single/Multi State's DONE (green) and WAIT (red) darker in light (DONE was 1.2:1); the Qt warning "No such slot FlowViewWindow::gotCenterTimeID" (`int32_t` for `uint32_t` in two connects; desktop too) | `re/discretestatewindow.cpp`, `mainwindow.cpp` |

Not done (risky or not cheap, left for later): m2 (Expand All Rows freezing on big traces), m6 (Sniffer colouring a
one-off change longer), m7 (File Comparison marking differing shared IDs), m8 (restoring open tools after a reload), m9
(Signal Viewer's first entry), m11 (Range State's defaults message), the FD "+48 B" badge overprint, time axis units,
serif dialog titles, the cookie banner (website), "dongle" wording in Preferences, Alt+F.

## Seconds, time from the first frame, Disconnect (owner 2026-12-13)

- **Seconds by default:** the time style is seconds unless another one was chosen in File > Preferences (the default
  of `Main/TimeSeconds`: main window, Preferences, Flow View).
- **Time starts at 0 on the first frame received**, also after Clear Frames or any other reset of the time basis; not
  with system-clock times (`CANConManager::refreshConnection`). A GVRET time sync answer that comes after frames were
  shown continues from the last time shown (`noteTimeDiscontinuity`). Loaded log files keep their own times (not
  decided by the owner).
- **Status bar after Disconnect:** "Not connected ..." (it kept "Connected to 1 bus"): `CANConManager::remove`.
- **Tests:** `tests/web/specs/timezero.spec.mjs` (fake rc1: first frame at 0 with traffic before the time sync, spaced
  as the device stamped, Clear Frames back to 0, Disconnect's status text and the port closed); the graph, temporal,
  flow view, tabs, timewrap and usability specs expect the x axes in seconds. Not yet run on the real rc1 (it was in a
  soak on 2026-12-13): `run.sh --rig`, sent frames on the same time line, two connections at once (one shared offset).

## Stages switched on: `enabledfeatures.h`

- **One list** of what is switched on: `enabledfeatures.h` (`Features::enabledFeature()`, one line per feature,
  with its stage). Stage 1: connection, trace, logging, Preferences, About, theme switch.
- `MainWindow::applyFeatures()` hides and disables every menu entry, panel and button of a feature that is off (a
  disabled action's shortcut is dead too); menus left empty disappear; the `show...()` slots return at once for a
  feature that is off (drag-and-drop, context menu "Add to graph", Ctrl+O included); Preferences hides the groups
  of windows that are off. Same on the desktop and in the browser.
- **To open a stage:** set its lines to `true`, check the window in light and dark and with CAN FD.

## Theme

- `theme.h/.cpp`: Light (SavvyCAN's normal look) / Dark (Fusion + dark palette) / Follow system (default, the
  OS's or the browser's `prefers-color-scheme`); Preferences > Theme and View > Dark Theme; `QSettings`
  `Main/Theme`. In the browser QSettings is the page's `localStorage` (`main.cpp` sets `WebLocalStorageFormat`:
  Qt's wasm `IniFormat` is a temporary file, lost on reload).
- Dark covers the palette, the trace's per-ID row colours (`kRowPaletteDark` in `utility.h`) and every
  `QCustomPlot` (themed when shown and on every switch: background, axes, ticks, grid, legend, titles).
- Graphs (stage 2): every colour above themed (`GraphParams::randomLineColor()`, the swatches, the selected pen; the
  plot's items in `Theme::applyToPlot`: text, tracer and brackets left in the default black follow the theme);
  `candatagrid.cpp`'s bit grid (New graph, and the DBC editor and sender once they are on).
- **Hard-coded colours left for later stages** (fix when the window is switched on):
  - DBC (stage 3): done 2026-10-30 (message colours readable in both themes, the signal editor's grid);
  - Sniffer, Flow view, Range state, Discrete state: done 2026-10-30 (stage 4 live RE tools); Frame Info: done
    2026-10-29 (byte graph colours per theme);
  - `candatagrid.cpp`: the DBC editor's signal colours (`signalColors`) are bright in both themes (names in black);
  - Scripting: `jsedit.cpp` syntax colours, line numbers, cursor and bracket colours.

## Hosting (decide before the first public build)

- The app is static (no server side). CAN data never leaves the browser; the app itself is a download of a few to
  tens of MB.
- **resolve-ev.com/resolve-can/savvycan on the shop (Shopify Oxygen)** is possible only if:
  - the wasm file fits Oxygen's **≤ 20 MB per file** (the full spike was 38.7 MB uncompressed; a stage-1 build
    should be smaller, to measure);
  - that route's Content-Security-Policy gains `'wasm-unsafe-eval'` (today the site's CSP blocks WebAssembly). This
    is a website PR.
- **Otherwise:**
  - a Cloudflare Worker + R2 on that same path, if resolve-ev.com's DNS is proxied through Cloudflare (to check);
  - or a subdomain such as `tools.resolve-ev.com` as a static container next to the forum on Sliplane.
- **GPL:** met by this public repo; every hosted build names its commit and links here.

## Rules for working here

- **Never open a pull request, issue or comment on collin80/SavvyCAN** (owner). This repo is a GitHub fork, and `gh pr
  create` in a fork defaults to the upstream repo: the default here is set to `isak-soderlund/web-savvycan`
  (`gh repo set-default`); always pass `--repo isak-soderlund/web-savvycan` anyway.
- Work on branches, merge into `main` here. Commit messages end with the repo's Co-Authored-By line.
- **The real rc1 only through `tests/web/run.sh --rig`** (owner 2026-10-29: real-rc1 tests on the rig), one rig user at a
  time (resolve-hil AGENTS.md); everything else against the fake rc1 and the browser mock.
- **Heavy jobs** (Qt/WebAssembly and desktop builds, sanitizer runs, Lighthouse) only through
  `scripts/heavy.sh <cmd>` (`~/.local/share/web-savvycan/heavy.sh` links to it): one at a time, in web-savvycan's own memory slice (`wscjobs.slice`,
  3G), separate from resolve-can's `rcanjobs.slice` where the rig's Windows VM runs (on 2026-10-28 a build in that
  shared slice got the VM killed). `-j$WSC_JOBS`; exit 137 = lower `-j`, never raise the cap.

## Risks

| Risk | What could go wrong | How it's handled |
| --- | --- | --- |
| **Shop gets slower** | The WebAssembly app ends up in the website's shared JS bundle, or is prefetched from other pages | Loaded only by its own route at runtime (script tag), never imported into shared code; links to it don't prefetch; `resolve-hil/tools/web/site_baseline.py compare` on the PR preview must show no other page slower or heavier |
| **Shop security** | Allowing WebAssembly (`'wasm-unsafe-eval'`) site-wide weakens the shop's CSP | Added for the tool's route only |
| **File size on Oxygen** | Oxygen's static files are ≤ 20 MB each; the full SavvyCAN wasm was 38.7 MB | Stage-1 build trimmed and measured; if over, `tools.resolve-ev.com` (static container next to the forum) or a Cloudflare Worker + R2 on the same path |
| **Browser support** | Web Serial is Chromium-only (and Firefox 151+); no iPhone | Stated on the page; desktop build for others |
| **Data loss while logging** | Tab crash or close | MVP: accepted by the owner (the log is lost); the label says so, closing the tab asks first. Later: branch `disklog-live` (written to disk as it runs) |
| **Frame loss in the browser** | Single-threaded wasm stalls on a busy bus | Ring buffer, batched parsing, visible dropped-frames counter; a full-load replay test |
| **Memory cap** | wasm32's 4 GB limits the in-memory window | A bounded window (scrolls), everything on disk |
| **Fork drift** | Upstream QT6WIP moves fast | Upstream changes taken in deliberately (merge from `upstream`), never automatically |
| **GPL** | Hosting a build without its source | This public repo; each hosted build names its commit |
| **Rig** | Heavy builds starve the rig's night tests | memcap + one build at a time (the lock above) |

## After the MVP (owner 2026-10-28)

A **"Karpathy-style" simplification review** of everything we added (Web Serial, frame store, logging, theme/UI, build
scripts, tests): less code, fewer abstractions and layers, delete what stage 1 doesn't need, plain readable code over
cleverness, one way to do each thing (e.g. one serial mock, one build path). Findings fixed on a branch, tests kept green.

## Decisions on the build (2026-10-28)

- Stage 1's web build leaves the scripting window (Qt Qml) out (`WEB_SAVVYCAN_SCRIPTING=OFF` for wasm): 5.7 MB less;
  scripting returns with its stage.
- Ship with the gzip loader (`build-wasm.sh`'s default: the page fetches `SavvyCAN.wasm.gz` and unpacks it; every file under Oxygen's 20 MB).
  Building Qt from source for JSPI (smaller still) is deferred.

## Found by the sanitizer builds (2026-10-28, for the simplification/fix pass)

- ASan/UBSan: `canframemodel.cpp:171`: load of value 190 for a `bool` (an uninitialised `bool` member, upstream).
  Fixed (the frame store's constructor); the simplified tree starts clean.
- TSan: data-race warnings at start-up, first in `QEvent::type()`. On the simplified tree 5, all events handed to
  another thread through Qt's posted-event queue (Qt's QMutex isn't visible to TSan in an uninstrumented Qt): Qt's
  D-Bus thread and the frame sender's thread; none in our code (docs/SIMPLIFY.md C2).
- clang: `canframemodel.cpp:689` compares two different enum types (upstream): a real bug (remote frames showed
  data in the decimal column), fixed.
