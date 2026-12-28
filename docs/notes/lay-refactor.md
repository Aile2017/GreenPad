# Refactoring of `.lay` File Handling

A work-tracking document for the fixes to the problems identified in `concerns.md` §1.
The tasks are listed in the order of execution. Check them off when completed.

---

## Phase A — Bug Fixes (Data Loss) — Priority: High

Fixes for the fields that `ConfigManager::LoadLayout()` reads, but that every write path silently
discards.
A `.lay` file with `cs=`, `fq=` or `fx=` loses these values the next time it is written.

### A-1  `SaveFontToLayFile` — keep `cs=` / `fq=` / `fx=`

- [x] Initialize the local variables `fontCS`, `fontQual` and `fontXWidth` with suitable default values before the read loop.
- [x] Add `case 0x6373` (`cs=`), `case 0x6671` (`fq=`) and `case 0x6678` (`fx=`) to the read loop, to save the existing values.
- [x] Add the output of `cs=`, `fq=` and `fx=` to the write block (omitted when equal to the default values: `cs=DEFAULT_CHARSET`, `fq=DEFAULT_QUALITY`, `fx=0`).

### A-2  `LayEditDlg::ParseLayData` — read `cs=` / `fq=` / `fx=`

- [x] Add the member variables `fontCS_`, `fontQual_` and `fontXWidth_` to `LayEditDlg` with suitable default values.
- [x] Add the three missing cases to the `switch` of `ParseLayData`.

### A-3  `LayEditDlg::SaveToFile` — write `cs=` / `fq=` / `fx=`

- [x] Add the output of `cs=`, `fq=` and `fx=` right after `ff=` (omitted when equal to the default values, as in A-1).

---

## Phase B — Structural Cleanup — Priority: Medium

Remove the duplicated code and gather the definition of the `.lay` format in one place.
The aim is to need changes in only one place when adding a field in the future.

### B-1  Introduce the `LayData` struct

- [x] Define `struct LayData` in `ConfigManager.h` (or a new header).
  Fields: `colors[7]`, `fontName`, `fontSize`, `fontWeight`, `fontFlags`,
  `fontCS`, `fontQual`, `fontXWidth`, `tabSize`, `scBits`, `wrapType`, `wrapWidth`, `wrapSmart`, `showLN`.
- [x] Add a `SetDefaults()` method that applies the built-in default values
  (system colors, wrap width 80 and so on).

### B-2  Extract the shared parser `ConfigManager::ParseLayBuf()`

- [x] Add `static void ParseLayBuf(unicode* buf, size_t len, LayData& out)` to `ConfigManager`.
- [x] Move the parse loop of `LoadLayout` (the canonical version that supports all fields) to `ParseLayBuf`.
- [x] Replace the parse loop of `LoadLayout` with a call to `ParseLayBuf`, then copy the fields from `LayData` to `DocType`.
- [x] Replace the parse loop of `LayEditDlg::ParseLayData` with a call to `ParseLayBuf`, then copy from `LayData` to the dialog's member variables.
- [x] Replace the read loop of `SaveFontToLayFile` (the step that reads the current values) with a call to `ParseLayBuf`.

### B-3  Extract the shared writer `ConfigManager::WriteLayBuf()`

- [x] Add `static size_t WriteLayBuf(unicode* out, const LayData& d)` to `ConfigManager` (returns the number of characters written).
- [x] Move the write block of `LayEditDlg::SaveToFile` (the one with the most complete set of fields) to `WriteLayBuf`.
- [x] Replace the write block of `LayEditDlg::SaveToFile` with a call to `WriteLayBuf`.
- [x] Replace the write block of `SaveFontToLayFile` with a call to `WriteLayBuf`.
- [x] Replace the block that creates a new `.lay` in `on_addfile` with a call to `WriteLayBuf`.

### B-4  Manage the default values in one place

- [x] Replace the handwritten default color blocks in three places (`LoadLayout`, the `LayEditDlg`
  constructor and `on_addfile`) with calls to `LayData::SetDefaults()`.

---

## Out of Scope (What Not to Do)

The following are intentionally out of scope.

- Merging `SaveFontToLayFile` and `SaveToFile`: their callers and responsibilities differ (overwriting only the font vs. a round trip of all items), so merging them would make things more complicated.
- Merging `LoadLayout` and `ParseLayData`: the types of their destinations differ. Sharing `ParseLayBuf` (B-2) is enough.

---

## Reference: Field Coverage Before the Refactoring

| Field | `LoadLayout` | `SaveFontToLayFile` | `ParseLayData` | `SaveToFile` | New file |
|---|:---:|:---:|:---:|:---:|:---:|
| ct ck cb cr cc cn cl | R | R/W | R | W | W |
| ft sz fw ff | R | W | R | W | W |
| tb sc wp ww ws ln | R | R/W | R | W | W |
| **cs** | R | ❌ | ❌ | ❌ | ❌ |
| **fq** | R | ❌ | ❌ | ❌ | ❌ |
| **fx** | R | ❌ | ❌ | ❌ | ❌ |

(R = read, W = write)

After completing phase A: all ❌ cells become R/W.
After completing phase B: the duplicated read and write logic is gathered in shared functions.
