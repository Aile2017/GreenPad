# セキュリティ点検結果

点検日: 2026-11-07 / 対象: main ブランチ (0c2737d 時点) / 方法: ソース目視レビュー(コード変更なし、動的テストなし)

今後の修正時の参照用。各項目の本文は点検時点の状態を記録している。修正したら「状態」欄を更新すること。

## 点検範囲

| 範囲 | 状況 |
|------|------|
| `GpExFilter.cpp`, `GpProc.h` | 全体を確認 |
| `GpMain.cpp` | 起動処理、`CreateExternalProcess`, `BootNewProcess`, `on_openselection`, 管理者権限再起動を確認 |
| `LangManager.cpp` | `Load`, `ParseValue`, `AutoLoad` を確認 |
| `kilib/app.cpp`, `kilib/file.cpp`, `kilib/cmdarg.cpp` | DLL ロード、ファイルオープン、引数解析を確認 |
| `editwing/ip_cursor.cpp` (Unicode 正規化), `ip_text.cpp` (読込バッファ) | 該当部分のみ |
| `ConfigManager.cpp` | INI 読込部の一部のみ |
| `kilib/textfile.cpp`, `RSearch.cpp`, `PcreSearch.*`, `Search.cpp`, レイアウト/キーワード解析 | **未精査** |

## 指摘事項

### 1. 言語ロケール指定にパス区切りを含められる(中) — 修正済み (2026-12-28)
- 対応: `AutoLoad` で英数字と `-` `_` 以外を含む値を無視し、自動検出に戻す。
- 場所: `GpMain.cpp` の `kmain()`(`-e<locale>` と INI `Language=` の取得)、`LangManager.cpp` `AutoLoad`(約 612-664 行)
- 内容: ロケール値を検証せず `lang\<loc>.lng` に連結して読む。`-e..\..\x` で `lang` 外の任意ファイルを言語ファイルとして読める。
- 影響: UI 文字列の差し替え。項目 2 と組み合わさると言語ファイル経由のメモリ破壊に繋がる。
- 修正案: `\` `/` `:` `..` を含む値は拒否する。英数字と `-` `_` のみ許可。

### 2. 言語ファイル文字列の固定長バッファへの無検査コピー(中) — 修正済み (2026-12-28)
- 対応: コピーを `lstrcpyn` に変更。言語ファイル由来の書式は `wsprintf` に渡さず `LangManager::Format`(長さ制限付き、`%d` `%u` `%s` `%%` のみ解釈)で展開する。下記の要確認箇所と、点検時に漏れていた `Search.cpp` の `IDS_REPLACEALLDONE` も対応。言語ファイルのパスは長さを確認してから組み立てる。
- 場所: `GpExFilter.cpp:179,186`(`wcscpy` → `TCHAR[32]`)
- 内容: `.lng` の `IDS_EXFILTER_PINNED` / `IDS_EXFILTER_COMMAND` が 32 文字以上でスタック破壊。
- 修正案: `lstrcpynW(dst, src, countof(dst))`。
- 同種の要確認箇所:
  - `GpExFilter.cpp:326,551,553` — `wsprintf(buf, fmt, ...)` の `fmt` が言語ファイル由来(書式文字列と出力長を制御できる)。`StringCchPrintf` 等で長さ制限し、書式指定子を検証する。
  - `LangManager.cpp:634,650,659` — `wsprintfW(path[MAX_PATH], L"%s\\%s.lng", langDir, loc)`。長い exe パスで溢れる。
  - `GpMain.cpp:2475` — `wsprintfW(langDir, ...)`。
  - `ConfigManager.cpp:490` — `wsprintf(title, titleFmt, layFileName_)` のバッファ長は未確認。

### 3. DLL を名前だけで読み込み(中) — 修正済み (2026-12-28)
- 対応: `App::LoadSysDLL`(`LOAD_LIBRARY_SEARCH_SYSTEM32`、未対応の Vista/7 ではフルパス)に統一。`SetDefaultDllDirectories` はシェル拡張への影響を避けるため不使用。点検時に漏れていた `version.dll` と、`pcre2-16.dll`(exe フォルダ限定に変更)も対応。
- 場所: `editwing/ip_cursor.cpp:800`(`NORMALIZ.DLL`)、`kilib/app.cpp:116,126`(`OLE32.DLL`, `COMCTL32.DLL`)
- 内容: フルパス指定・`SetDefaultDllDirectories` なし。`App::hasSysDLL()` は常に `true` を返す空実装。exe/作業フォルダの偽 DLL が優先される(DLL プランティング)。
- 修正案: 起動直後に `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32)`(Vista では KB2533623 が必要なので `GetProcAddress` で存在確認)、または `LoadLibraryEx(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`。

### 4. `cmd.exe` を名前だけで起動(低〜中) — 修正済み (2026-12-28)
- 対応: `CreateExternalProcess` で、`cmd` / `cmd.exe` で始まるコマンドはシステムディレクトリの `cmd.exe` をフルパスで起動する。`PATH` 先頭追加は仕様として残し、前提を `external-filter-spec.md` に明記。
- 場所: `GpExFilter.cpp:425`、`GpMain.cpp:148`(`CreateExternalProcess`)
- 内容: `CreateProcess(NULL, "cmd.exe /c ...")` は exe のフォルダを先に検索する。さらに子プロセスの `PATH` 先頭に GreenPad のフォルダを追加している(これは仕様: ポータブルなツールを同梱できるようにするため)。
- 影響: GreenPad のフォルダが他者に書き込める場合、偽の `cmd.exe` 等が実行される。
- 修正案: `%ComSpec%` またはシステムディレクトリからのフルパスで起動する。`PATH` 先頭追加は仕様として残すなら、ドキュメントに前提(フォルダは信頼できる場所)を明記する。

### 5. 外部フィルター出力バッファの 32 ビット計算(低) — 修正済み (2026-12-28)
- 対応: stdout は 256MB を上限とし、超過時は本文を変更せずエラー表示。stderr は 64KB まで保持し残りは読み捨てる。バッファ拡張の失敗時に、途中で切れた出力で本文を置き換えていた問題も修正。
- 場所: `GpExFilter.cpp:488`(stdout)、`GpExFilter.cpp:54`(stderr)
- 内容: `DWORD` の `cap * 2 + n` がオーバーフローすると不正サイズで `HeapReAlloc` 後に `memcpy`。約 2GB 超の出力が必要なため発生確率は低い。
- 修正案: 出力サイズに上限(例: 256MB)を設け、超えたら打ち切ってエラー表示。

## 確認済みで問題なしとしたもの
- 外部フィルターで任意コマンドが実行されるのは仕様(`docs/external-filter-spec.md`)。INI の `FilterHistory`/`FilterPin` はダイアログに表示されるだけで、OK 押下まで実行されない。
- `on_openselection` の URL 起動は `http(s)`/`ftp(s)` 接頭辞のみ `ShellExecute` に渡す。ユーザー操作が前提。
- 外部フィルターの一時ファイルは `GetTempFileName` で作成(作成自体は安全)。選択テキストが平文で一時フォルダに残る点は注意(処理後に `DeleteFile` で削除)。
- `BootNewProcess` / `-l` 付き起動の引数はダブルクォートで囲んでいる。パス中の `"` のエスケープは未確認。
- `LangManager::AutoLoad` 内のロケール配列コピー(`normalized`, `reduced`, `langOnly`)は `LOCALE_NAME_MAX_LENGTH` 以内に収まるよう見える。

## 今後の点検候補(優先度順)
1. `kilib/textfile.cpp` — 文字コード変換とバッファ計算(ファイルを開く経路で最も外部入力に近い)。
2. `editwing/ip_text.cpp` の読込バッファ、`kilib/file.cpp` の 32 ビット版サイズ処理。
3. `RSearch.cpp`(自前正規表現)と `PcreSearch.*` — 巨大入力・悪意あるパターンでの処理時間とメモリ。
4. レイアウト(`.lay`)・キーワード(`.kwd`)・INI の解析、`ConfigManager.cpp` の残り。
5. 余裕があれば `-fsanitize=address,undefined` のビルドと、不正な `.lng` / テキストファイルを使ったファジング。

## 推奨する修正順
項目 1〜5 はすべて修正済み。次は「今後の点検候補」を参照。
