# Key Map Specification

Status: implemented (2026-12-28) in `KeyMap.cpp` / `KeyMap.h` and `GpMain.cpp`.

The assignment of keys to functions can be changed with a definition file. Two-stroke keys such as WordStar's `Ctrl+K S` are supported too.

## 1. Scope

In scope:
- Existing commands (the functions of the menus and accelerators)
- Cursor movement and editing keys (previously fixed in `CurEvHandler::on_key()`)
- Five additional functions (5.3)

Out of scope:
- WordStar block operations (`Ctrl+K B` / `K` / `C` / `V` and so on)
- Normal text input, keys inside dialogs, and menu access such as `Alt+F`
- Keys with three or more strokes, and symbol keys (their position depends on the keyboard layout)
- A screen to edit the key assignments

## 2. Definition File

- Location: `key\<name>.key` in the same folder as `GreenPad.exe`
- Selection: `KeyMap=<name>` in the common settings of `GreenPad.ini`. If it is empty or missing, the built-in standard assignments are used. Takes effect at the next start
- `<name>` can only contain letters, digits, `-` and `_` (so that it can not point outside the folder)
- UTF-8 (a BOM is accepted), up to 256 KB. Everything from `;` or `#` to the end of the line is a comment
- GreenPad never writes to this file
- `key\default.key`, with the same contents as the standard assignments, is bundled as a starting point for custom definitions. Deleting or breaking it does not affect the built-in standard assignments

```ini
; key = function
Ctrl+E   = CursorUp
Ctrl+K S = SaveFile
F6       = None
```

### 2.1 Writing Keys
- Join the modifiers `Ctrl`, `Shift` and `Alt` with `+`. Separate the first and second strokes with a blank
- Key names: `A`-`Z`, `0`-`9`, `F1`-`F24`, `Enter` `Esc` `Tab` `Space` `Backspace` `Delete` `Insert` `Home` `End` `PageUp` `PageDown` `Up` `Down` `Left` `Right`
- `Delete` can also be written `Del`, and `Insert` can be written `Ins`
- Key names and function names are not case-sensitive
- The first stroke of a two-stroke key must include `Ctrl` or `Alt`, or be one of `F1`-`F24`
- Letters, digits and `Space` without modifiers, or with `Shift` only, can not be defined as one-stroke keys (they would get in the way of typing)
- Do not write modifiers for the second stroke. `Ctrl` and `Shift` are ignored if present. `Alt`, and `Esc` (which is used to cancel), are errors

### 2.2 Precedence
1. The built-in standard assignments are loaded
2. The lines of the definition file are applied from top to bottom. For the same key, the last line wins
3. `None` removes the assignment of the key. Pressing it then does nothing
4. When a key becomes the first stroke of a two-stroke key, its one-stroke assignment is disabled (for example, defining `Ctrl+K S` disables the standard `Ctrl+K`, delete to the end of the line)
5. If the definition file uses the same key both as a one-stroke key and as a first stroke, it is an error and the one-stroke line is ignored

### 2.3 Errors
- Only the lines with errors are ignored. The rest is applied
- The file name, line numbers and contents are shown together, once, at startup (if there are many, the first few and the total number)
- If the specified file does not exist, this is reported too and GreenPad starts with the standard assignments

## 3. Behavior of Two-Stroke Keys
- The first stroke starts a waiting state, and `^K` or similar is shown at the left end of the status bar. There is no time limit
- The second stroke is the same whether `Ctrl` is still held or released
- `Esc` or an undefined key cancels. That key is neither typed nor executed
- Switching windows, clicking the mouse, opening a menu and starting an IME composition also cancel
- Pressing `Ctrl` or `Shift` alone does not cancel
- Auto-repeat from holding a key down is ignored while waiting and right after the second stroke
- A combination with `Alt` cancels the waiting state, and the key is then processed as usual (menu access and so on)
- Even when the IME is on, the second stroke is taken as a key and is not passed to the IME. While there is text being composed, the IME has priority and the key map is not applied

## 4. Relation to Other Features
- The keys shown on the right side of the menus are made from the actual assignments. If there are several, the first one written in the definition file is shown, or else the first standard one. Nothing is shown if there is no assignment
- Functions that can not be selected in the menu at the moment are not executed by keys either (same as before)
- The `Delete` menu item shows the key of `DeleteChar`
- `Q`, `Esc`, `Space` and `Shift+Space` in read-only mode are fixed. Editing functions are disabled whatever their key. If `Ctrl+Q` has an assignment, that assignment has priority
- Moving and selecting are different functions. Adding `Shift` does not automatically select
- The cursor functions do not work while another window, such as the find dialog, has the focus
- `Ctrl+Alt` combinations are only processed when explicitly defined (so as not to get in the way of typing with AltGr)

## 5. Function Names

### 5.1 Existing Commands
| Category | Function names |
|---|---|
| File | `NewFile` `OpenFile` `ReopenFile` `OpenElevated` `RefreshFile` `SaveFile` `SaveFileAs` `Print` `PageSetup` `SaveAndExit` `DiscardAndExit` `Exit` `QuickExit` |
| Edit | `Undo` `Redo` `Cut` `Copy` `Paste` `SelectAll` `DateTime` `InsertUnicode` `ExternalFilter` `DeleteToLineEnd` `DeleteToLineStart` `DeleteToFileEnd` `DeleteToFileStart` |
| Search | `Find` `FindNext` `FindPrev` `JumpToLine` `TagJump` `SelectionLength` |
| View | `NoWrap` `WrapWidth` `WrapWindow` `ZoomReset` `ZoomIn` `ZoomOut` `ZoomDialog` `ChooseFont` `StatusBar` `LineNumber` `Underline` `ReadOnly` |
| Others | `Config` `ExternalCommand` `Help` `NextWindow` `PrevWindow` |

### 5.2 Cursor Movement and Editing (turned into commands)
| Move | Select |
|---|---|
| `CursorUp` `CursorDown` `CursorLeft` `CursorRight` | `SelectUp` `SelectDown` `SelectLeft` `SelectRight` |
| `WordLeft` `WordRight` | `SelectWordLeft` `SelectWordRight` |
| `LineStart` `LineEnd` `FileStart` `FileEnd` | `SelectLineStart` `SelectLineEnd` `SelectFileStart` `SelectFileEnd` |
| `CursorUp3` `CursorDown3` (three lines at a time) | `SelectUp3` `SelectDown3` |
| `ScreenTop` `ScreenBottom` | `SelectScreenTop` `SelectScreenBottom` |
| `PageUp` `PageDown` `MatchingBrace` | `SelectPageUp` `SelectPageDown` `SelectMatchingBrace` |

Editing: `DeleteChar` `DeleteCharBack` `DeleteWord` `DeleteWordBack` `ToggleInsert` `Indent` `Unindent`

### 5.3 Additional Functions
| Function name | Behavior | Estimate |
|---|---|---|
| `ScrollUp` / `ScrollDown` | Scroll by one line without moving the cursor | Only calls the existing `ViewImpl::UpDown()` |
| `ScreenTop` / `ScreenBottom` | Move the cursor to the first / last line on the screen | 10-20 lines each. The destination is computed from the scroll position |
| `DeleteLine` | Delete the line with the cursor, including its line break. If several lines are selected, delete all of them (a line is not included if the selection ends at its start). On the last line, only the contents are deleted | 10-20 lines. Undone in one step |

The built-in standard assignments do not assign keys to these.

## 6. Bundled WordStar Style Definition `key\wordstar.key`

| Key | Function | Key | Function |
|---|---|---|---|
| `Ctrl+E` / `X` | `CursorUp` / `CursorDown` | `Ctrl+Q S` / `D` | `LineStart` / `LineEnd` |
| `Ctrl+S` / `D` | `CursorLeft` / `CursorRight` | `Ctrl+Q E` / `X` | `ScreenTop` / `ScreenBottom` |
| `Ctrl+A` / `F` | `WordLeft` / `WordRight` | `Ctrl+Q R` / `C` | `FileStart` / `FileEnd` |
| `Ctrl+R` / `C` | `PageUp` / `PageDown` | `Ctrl+Q F` / `A` | `Find` (find and replace share one dialog) |
| `Ctrl+W` / `Z` | `ScrollUp` / `ScrollDown` | `Ctrl+Q Y` | `DeleteToLineEnd` |
| `Ctrl+G` | `DeleteChar` | `Ctrl+Q Delete` | `DeleteToLineStart` |
| `Ctrl+T` / `Y` | `DeleteWord` / `DeleteLine` | `Ctrl+K S` | `SaveFile` |
| `Ctrl+V` | `ToggleInsert` | `Ctrl+K D` / `X` | `SaveAndExit` |
| `Ctrl+L` | `FindNext` | `Ctrl+K Q` | `Exit` (asks if there are unsaved changes) |
| `Ctrl+U` | `Undo` | `Ctrl+K P` | `Print` |
| | | `Ctrl+K A` | `SelectAll` (because `Ctrl+A` is no longer available) |

Notes:
- `Ctrl+C`, `V`, `X` and `Z` have different meanings. Use `Ctrl+Insert`, `Shift+Insert` and `Shift+Delete` to copy, paste and cut. `Redo` is assigned to `Ctrl+Shift+Z`
- `Ctrl+G` is no longer available for the external filter, so it is assigned to `Ctrl+K G`
- Leaving the standard `Ctrl+Shift+E` (discard and exit) next to `Ctrl+E` would be dangerous, so `Ctrl+Shift+E` `X` `S` `D` `A` `F` `R` `C` are assigned to the corresponding `Select...` functions
- The standard `Ctrl+Shift+U` (delete to the start of the file) and `Ctrl+Shift+K` (delete to the end of the file) are also dangerous next to `Ctrl+U` and `Ctrl+K`, so they are disabled with `None`

## 7. Implementation
1. Give `ID_CMD_*` IDs to the cursor operations and additional functions, and call them from `GreenPadWnd::on_command()`
2. A new class `KeyMap` (`KeyMap.cpp` / `.h`) holds the standard assignment table, file loading, matching and conversion of keys to text. No STL. Add it to all the build files in `Makefiles/`
3. Replace `TranslateAccelerator()` in `GreenPadWnd::PreTranslateMessage()` with the `KeyMap` matching. As the standard function does, update the menu as for `WM_INITMENU` and check whether the item is grayed before executing
4. Convert `VK_PROCESSKEY` in the second stroke back to the original key with `ImmGetVirtualKey()`
5. Remove the fixed processing in `CurEvHandler::on_key()` after moving it to `KeyMap`
6. Replace the part of the menu texts after the tab once the language file has been applied. The keys written in the `.lng` files and resources are not changed
7. Add the error messages to all six language files
8. Update `docs/keybindings.md`. Remove `F5` (reload), whose assignment was dropped earlier

## 8. Acceptance Criteria
- Without `KeyMap`, all keys behave as before
- The contents of the bundled `default.key` match the built-in standard assignments
- With the bundled `wordstar.key`, all the keys in the table of section 6 work
- The second stroke is accepted in all combinations of with / without `Ctrl` and IME on / off
- After cancelling, the character of the second stroke is not entered in the text
- Lines with errors, very long lines, huge files and missing files do not cause a crash
- In read-only mode, no assignment changes the text
