# Security Review Results

Review date: 2026-11-07 / Target: main branch (as of 0c2737d) / Method: manual source review (no code changes, no dynamic testing)

A reference for future fixes. The text of each item records the state at the time of the review. Update the status when an item is fixed.

## Scope

| Area | Status |
|------|--------|
| `GpExFilter.cpp`, `GpProc.h` | Reviewed completely |
| `GpMain.cpp` | Reviewed startup, `CreateExternalProcess`, `BootNewProcess`, `on_openselection` and the elevated restart |
| `LangManager.cpp` | Reviewed `Load`, `ParseValue` and `AutoLoad` |
| `kilib/app.cpp`, `kilib/file.cpp`, `kilib/cmdarg.cpp` | Reviewed DLL loading, file opening and argument parsing |
| `editwing/ip_cursor.cpp` (Unicode normalization), `ip_text.cpp` (read buffer) | Relevant parts only |
| `ConfigManager.cpp` | Only part of the INI reading |
| `kilib/textfile.cpp` | Reviewed completely (2026-12-28, see "Additional Review" below) |
| `RSearch.cpp`, `PcreSearch.*`, `Search.cpp`, layout / keyword parsing | **Not reviewed in detail** at that time (see items 11-15) |

## Findings

### 1. The language locale can contain path separators (medium) — fixed (2026-12-28)
- Fix: `AutoLoad` ignores values with anything other than letters, digits, `-` and `_`, and falls back to automatic detection.
- Location: `kmain()` in `GpMain.cpp` (reading `-e<locale>` and `Language=` from the INI), `AutoLoad` in `LangManager.cpp` (around lines 612-664)
- Details: The locale is joined into `lang\<loc>.lng` and read without validation. `-e..\..\x` can read any file outside `lang` as a language file.
- Impact: Replacement of UI strings. Combined with item 2, it leads to memory corruption through a language file.
- Suggested fix: Reject values containing `\`, `/`, `:` or `..`. Allow only letters, digits, `-` and `_`.

### 2. Unchecked copies of language file strings into fixed-size buffers (medium) — fixed (2026-12-28)
- Fix: The copies now use `lstrcpyn`. Formats that come from a language file are no longer passed to `wsprintf`, but expanded with `LangManager::Format` (length-limited, only interprets `%d`, `%u`, `%s` and `%%`). The places to check listed below, and `IDS_REPLACEALLDONE` in `Search.cpp`, which the review had missed, were fixed too. The length of the language file path is checked before building it.
- Location: `GpExFilter.cpp:179,186` (`wcscpy` into `TCHAR[32]`)
- Details: The stack is corrupted if `IDS_EXFILTER_PINNED` / `IDS_EXFILTER_COMMAND` in a `.lng` file has 32 characters or more.
- Suggested fix: `lstrcpynW(dst, src, countof(dst))`.
- Similar places to check:
  - `GpExFilter.cpp:326,551,553` — `fmt` in `wsprintf(buf, fmt, ...)` comes from a language file (which controls both the format string and the output length). Limit the length with `StringCchPrintf` or similar, and validate the format specifiers.
  - `LangManager.cpp:634,650,659` — `wsprintfW(path[MAX_PATH], L"%s\\%s.lng", langDir, loc)`. Overflows with a long exe path.
  - `GpMain.cpp:2475` — `wsprintfW(langDir, ...)`.
  - `ConfigManager.cpp:490` — the buffer length of `wsprintf(title, titleFmt, layFileName_)` was not checked.

### 3. DLLs loaded by name only (medium) — fixed (2026-12-28)
- Fix: All of them now use `App::LoadSysDLL` (`LOAD_LIBRARY_SEARCH_SYSTEM32`, or a full path on Vista/7 systems that do not support it). `SetDefaultDllDirectories` is not used, to avoid affecting shell extensions. `version.dll`, which the review had missed, and `pcre2-16.dll` (now loaded only from the exe folder) were fixed too.
- Location: `editwing/ip_cursor.cpp:800` (`NORMALIZ.DLL`), `kilib/app.cpp:116,126` (`OLE32.DLL`, `COMCTL32.DLL`)
- Details: No full path and no `SetDefaultDllDirectories`. `App::hasSysDLL()` is an empty implementation that always returns `true`. A fake DLL in the exe or working folder has priority (DLL planting).
- Suggested fix: Call `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32)` right after startup (Vista needs KB2533623, so check that it exists with `GetProcAddress`), or use `LoadLibraryEx(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`.

### 4. `cmd.exe` started by name only (low to medium) — fixed (2026-12-28)
- Fix: `CreateExternalProcess` starts commands beginning with `cmd` / `cmd.exe` with the full path of `cmd.exe` in the system directory. Prepending to `PATH` is kept by design, and the assumption is documented in `external-filter-spec.md`.
- Location: `GpExFilter.cpp:425`, `GpMain.cpp:148` (`CreateExternalProcess`)
- Details: `CreateProcess(NULL, "cmd.exe /c ...")` searches the exe folder first. In addition, the GreenPad folder is prepended to the `PATH` of the child process (this is by design, so that portable tools can be bundled).
- Impact: If others can write to the GreenPad folder, a fake `cmd.exe` or other program is executed.
- Suggested fix: Start it with `%ComSpec%` or a full path from the system directory. If prepending to `PATH` stays by design, document the assumption that the folder is a trusted location.

### 5. 32-bit size calculation of the external filter output buffer (low) — fixed (2026-12-28)
- Fix: stdout is limited to 256 MB. Above that, the text is not changed and an error is shown. Up to 64 KB of stderr are kept and the rest is discarded. Also fixed: when growing the buffer failed, the text was replaced with truncated output.
- Location: `GpExFilter.cpp:488` (stdout), `GpExFilter.cpp:54` (stderr)
- Details: If the `DWORD` calculation `cap * 2 + n` overflows, `HeapReAlloc` is called with a wrong size, followed by `memcpy`. It needs more than about 2 GB of output, so it is unlikely.
- Suggested fix: Set a limit on the output size (for example 256 MB), stop above it and show an error.

## Additional Review: `kilib/textfile.cpp` (2026-12-28, as of eedc160)

Method: manual review of the whole file, plus random input tests of all 27 character encodings with an inaccessible page right after the input, write-and-read-back tests, and reproduction with GreenPad.exe. Line numbers are those at the time of the review.

### 6. The last character disappears in EUC-JP / ISO-2022 encodings (high, data corruption) — fixed (2026-12-28)
- Fix: Only a double-byte character cut off at the end of the file is treated specially (replaced with U+FFFD). Everything else is processed to the end. Also fixed: reading stopped when one read block contained only escape codes.
- Location: `rIso2022::ReadBuf` (line 1658, `if( p+1>=end ) goto outofloop;`)
- Details: It ends without processing the last byte. Affects EUC-JP, ISO-2022-JP/KR/CN and HZ. The last byte is usually a line break, but in files that do not end with one, the last ASCII character disappears.
- Impact: Just opening and saving changes the file. Confirmed with GreenPad.exe (EUC-JP, 900 to 899 bytes).
- Suggested fix: Check for the next byte only for double-byte characters.

### 7. Write failures are not detected when saving (high, data loss) — fixed (2026-12-28)
- Fix: `FileW` records the first write error and `Close()` returns the result. On failure, `Save` shows an error (`IDS_SAVEINCOMPLETE`) and keeps the text marked as unsaved ("Save and Exit" does not exit either). The modification time is read again, so that the user is not asked to reload the damaged file. Confirmed with GreenPad.exe by locking the file to make writing fail.
- Related fixes: The external filter is not run if writing its temporary file fails (checked in the code only). The check for write access in `OpenByMyself` used `TextFileW`, which empties the file when opening it (opening an empty file in an encoding with a BOM wrote the BOM to it). It now opens the file without emptying it.
- Additional change (save method): To overwrite an existing file, the complete text is first written to a temporary file (`gp*.tmp`) in the same folder, which then replaces the original with `ReplaceFile` (`CreateTempForReplace` / `ReplaceByTemp`). If writing the temporary file fails, the original file is not changed. ACLs, attributes, the creation time and alternate streams (such as Zone.Identifier) are carried over.
- Cases that switch to overwriting directly: links (symbolic / hard), when the owner would change, when there is no permission to create files in the folder, when the replacement fails, and others. If overwriting directly after a failed replacement fails too, the completed temporary file is kept and its location is shown.
- Remaining limitation: If the temporary file can not be created, and overwriting directly then fails halfway, the original contents are not restored (the text stays in the editor).
- Location: `FileW::Flush` in `kilib/file.cpp` (line 228), `Document::SaveFile`, `GreenPadWnd::Save`
- Details: The return value of `WriteFile` is not checked. `CREATE_ALWAYS` empties the original before writing, so if the disk is full or the network is disconnected, the contents are lost and the file is still considered saved. Checked in the code only; an actual write failure was not reproduced at the time of the review.
- Suggested fix: Record the failure, show an error in `Save` and keep the modified flag. If possible, write to a temporary file and then replace the original.

### 8. Reads past the end of the input (medium, crash) — fixed (2026-12-28)
- Fix: Added range checks in all the places below. The random input tests of all 27 encodings no longer read past the end, and the decoding results of the 22 encodings not concerned match those before the fix.
- Details: If the file size is a multiple of 4096, the page after the end is invalid and an access violation crashes the program. At most a few bytes are read, and nothing is written.
- Location:
  - `rBasicUTF::ReadBuf` (line 387): calls `PeekC()` without checking `Eof()` when the input ends with CR. ISO-8859-1, UTF-16/32 and others. It also happens with ordinary files (such as UTF-16 with CR line breaks).
  - `PeekC` of `rUtf1` / `rUtf9` / `rUtfOFSS` / `rUtfEBCDIC`: multi-byte characters cut off halfway.
  - `rUtf7::fillbuf` (line 752): `Max(int(fb-fe),8)` should be `Min(fe-fb,8)`.
  - `rSCSU::GetChar` (line 857): `fb+skip>fe` should be `>=`.
  - `rIso2022::ReadBuf` (line 1664): reads `*p` when `p==fe`.
  - `CharNextGB18030` (line 1204): reads `p[2]` and `p[3]` without a range check.
- Impact: Confirmed that GreenPad.exe crashes with crafted files opened by automatic detection (4096 bytes with a UTF-7 / UTF-9 BOM), and with a 4096-byte UTF-16 file ending with CR.

### 9. Opening an empty file, or one with only `+`, as UTF-7 runs away (medium, crash) — fixed (2026-12-28)
- Fix: Changed the initial value of `rest` to 0.
- Location: `rUtf7` (initial value `rest = -1`, lines 719-789)
- Details: If there are no characters to decode, `rest` stays negative, `Eof()` becomes false, and memory before `buf[]` keeps being read. Confirmed that GreenPad.exe crashes with `-c65000`. It does not happen with automatic detection.
- Suggested fix: Set the initial value of `rest` to 0.

### 10. Minor (low) — fixed (2026-12-28)
- Fix: Fixed all four items below. For the missing character after CR, reading all 27 encodings with read sizes 24 to 199 and comparing the results confirmed that it is solved (before the fix it happened with UTF-1/9, OFSS-UTF, UTF-EBCDIC, SCSU and BOCU-1). The failure paths of `chardet` / MLang were checked in the code only.
- In formats where `PeekC()` changes the state (UTF-1/9, SCSU, BOCU-1 and others), the next character may be lost if there is a CR right before the end of a read block.
- `SCSU_slide` is a static variable, so the window settings of the previously opened file remain for the next file.
- `chardetAutoDetection` does not call `destroy` when `handleData` fails (leak).
- `MLangAutoDetection` uses the result array without checking the return value of `DetectInputCodepage`.

### No Problems Found
- No write past the end of the output buffer happened during the tests.
- No reads past the end were detected either for UTF-8, Shift_JIS, GBK, Big5, UHC, Johab, CNS, cp1252 and BOCU-1.

## Additional Review: Regular Expressions, Replace, Settings and Keyword Definitions (2026-12-28, all fixed)

### 11. Out-of-bounds writes when reading `.kwd` files (high, memory corruption)
- `Document::SetKeyword` in `editwing/ip_parse.cpp`: writes past `flags[4]` if the first line has 5 characters or more, and past `CommentStr_[8]` if the line comment symbol has 8 characters or more.
- If the keyword area is too small, the NULL from `Keyword::New` is used without a check (definitions over 64 KB, or CR-only line breaks). A symbol of 65536 characters overflows the length to 0. The size calculation reads past the end of the file.
- Reproduction: GreenPad.exe crashes or hangs with each of these files. Fix: range checks and a corrected calculation of the area size. Keywords that do not fit in 64 KB are not registered.

### 12. Out-of-bounds writes with long INI values (high, memory corruption)
- `IniFile::GetStrinSect` passed the number of characters to `TS.alloc` as the number of bytes. A `FilterCmd1` of 12000 characters crashed at startup. Saving the search history (`Search.h`) had the same mistake.
- `GpStBar::dt_buf_` overflows if a document type name has 64 characters or more (crash confirmed).
- `NewfileLB` was used as an array index without a range check. Creating a `.kwd` / `.lay` file with a long name overflowed by 4 characters. All fixed.

### 13. Regular expression "Replace All" gives wrong results with `\1` and similar (high, data corruption)
- The replacement string was used after it had been freed, so all lines were replaced with the contents of another line. Fixed by passing the ownership to the replace command. If the expanded result is too large, nothing is replaced and an error is shown.

### 14. Hangs and crashes of the built-in regular expression engine (medium)
- `RSearch.cpp`: `(a*)*b` loops forever, the processing time of `(a|b|ab)*c` explodes, and very long patterns overflow the stack. It is always used to determine the document type, so the contents of the INI file alone can prevent GreenPad from starting.
- Fix: Changed to a method that examines each state only once per position. Patterns are limited to 4096 characters and 200 nested parentheses (above that, nothing matches). A `\$` at the end is now treated as a character and not as the end of the line. 60,000 random cases were compared with Python's `re` and matched, except for 2 that differ in the interpretation of repeating an empty string.

### 15. PCRE2 search and plain search (medium)
- The processing time of backward searches grows quadratically with long lines (hang with a line of 300,000 characters). Lines containing unpaired surrogates are not found even if there is a match. Fixed.
- The plain backward search misses a match exactly at the start position, and reads past the end of the line. Fixed.

### 16. Hang when the external filter output exceeds the limit (medium)
- `GpExFilter.cpp`: Only `cmd.exe` was terminated when the limit was exceeded. If a command kept running after its output was closed, GreenPad waited for it and stopped responding (reproduced).
- Fix: `cmd.exe` is put in a job, and everything started from it is terminated together. Nothing is stopped when the filter ends normally.

### 17. Uninitialized variable read in the automatic encoding detection (low)
- `chardetAutoDetection` in `kilib/textfile.cpp`: If getting the detected name fails, the uninitialized `charset` is used in the comparison. Fixed by initializing it with an empty string.

### Remaining Issues
- With PCRE2, exponential patterns such as `(a|a)*b` take time on each line until the PCRE2 limit is reached (only for patterns entered by the user).
- The built-in engine does not treat `-`, `^` and `]` outside `[ ]` as characters, and stops parsing there (`\-` and similar can be used).
- SCSU dynamic windows for the supplementary planes (such as emoji) can not be read (checked in the code only).
- When the screen is captured repeatedly, part of the text is sometimes missing (as often as before the fixes). It is not known whether this happens on the real screen.

## Checked and Considered Not a Problem
- Running arbitrary commands with the external filter is by design (`docs/external-filter-spec.md`). `FilterHistory` / `FilterPin` from the INI are only shown in the dialog, and are not executed until OK is pressed.
- `on_openselection` passes only URLs with an `http(s)` / `ftp(s)` prefix to `ShellExecute`. It requires a user action.
- The temporary file of the external filter is created with `GetTempFileName` (the creation itself is safe). Note that the selected text stays in the temporary folder as plain text (it is deleted with `DeleteFile` afterwards).
- The arguments of `BootNewProcess` and of starting with `-l` are enclosed in double quotes. Escaping of `"` in paths was not checked.
- The copies into the locale arrays in `LangManager::AutoLoad` (`normalized`, `reduced`, `langOnly`) appear to fit in `LOCALE_NAME_MAX_LENGTH`.

## Candidates for Future Reviews (in order of priority)
1. (Done) `kilib/textfile.cpp` — see "Additional Review" above.
2. The read buffer in `editwing/ip_text.cpp`, and the size handling of the 32-bit version in `kilib/file.cpp`.
3. (Done) `RSearch.cpp` (built-in regular expressions) and `PcreSearch.*` — processing time and memory with huge input and malicious patterns.
4. (Done) Parsing of layouts (`.lay`), keywords (`.kwd`) and the INI, and the rest of `ConfigManager.cpp`.
5. If time permits, a build with `-fsanitize=address,undefined`, and fuzzing with malformed `.lng` and text files.

## Recommended Order of Fixes
Items 1-5 are all fixed. Items 6-17 from the additional reviews are fixed too. What remains is "Remaining Issues" and review candidates 2 and 5.
