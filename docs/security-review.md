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
| `kilib/textfile.cpp` | 全体を確認(2026-12-28、下記「追加点検」) |
| `RSearch.cpp`, `PcreSearch.*`, `Search.cpp`, レイアウト/キーワード解析 | **未精査** |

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

## 追加点検: `kilib/textfile.cpp`(2026-12-28、eedc160 時点)

方法: 全体の目視に加え、入力直後にアクセス不可ページを置いた全 27 文字コードのランダム入力テスト、書き込み→読み戻しの一致テスト、GreenPad.exe での再現確認。行番号は点検時点のもの。

### 6. EUC-JP / ISO-2022 系で末尾の 1 文字が消える(高・データ破壊) — 修正済み (2026-12-28)
- 対応: 2 バイト文字がファイル末尾で切れている場合だけ特別扱い(U+FFFD に置換)し、それ以外は最後まで処理する。読み込みの一区切りが切替コードだけのとき、そこで読み込みが終わる問題も修正。
- 場所: `rIso2022::ReadBuf`(1658 行 `if( p+1>=end ) goto outofloop;`)
- 内容: 最後の 1 バイトを処理せずに終わる。対象は EUC-JP, ISO-2022-JP/KR/CN, HZ。多くは末尾の改行だが、改行で終わらないファイルでは最後の ASCII 文字が消える。
- 影響: 開いて保存するだけでファイルが変わる。GreenPad.exe で確認(EUC-JP 900 → 899 バイト)。
- 修正案: 2 バイト文字のときだけ次のバイトの有無を確認する。

### 7. 保存時の書き込み失敗を検出しない(高・データ消失) — 修正済み (2026-12-28)
- 対応: `FileW` が最初の書き込みエラーを記録し、`Close()` が結果を返す。`Save` は失敗時にエラー(`IDS_SAVEINCOMPLETE`)を表示し、未保存の状態を保つ(「保存して終了」でも終了しない)。壊れたファイルの再読み込みを促さないよう更新日時も取り直す。ファイルをロックして書き込みを失敗させ、GreenPad.exe で確認。
- 関連修正: 外部フィルターの一時ファイルの書き込み失敗時は実行を中止(コード上の確認のみ)。`OpenByMyself` の書き込み可否の確認が、中身を消して開く `TextFileW` を使っていたため(空ファイルを BOM 付き文字コードで開くと BOM が書き込まれた)、消さない開き方に変更。
- 追加対応(保存方式): 既存ファイルの上書きは、同じフォルダの一時ファイル(`gp*.tmp`)に全文を書き終えてから `ReplaceFile` で入れ替える(`CreateTempForReplace` / `ReplaceByTemp`)。一時ファイルの書き込みに失敗した場合、元のファイルは変更されない。ACL・属性・作成日時・代替ストリーム(Zone.Identifier など)は引き継ぐ。
- 直接上書きに切り替える場合: リンク(シンボリック/ハード)、所有者が変わる場合、フォルダに作成権限がない場合、入れ替えに失敗した場合など。入れ替えに失敗した後の直接上書きにも失敗したときは、完成済みの一時ファイルを残して場所を表示する。
- 残る制限: 一時ファイルを作れずに直接上書きし、それも途中で失敗した場合は、元の内容は戻らない(本文はエディタに残る)。
- 場所: `kilib/file.cpp` `FileW::Flush`(228 行)、`Document::SaveFile`、`GreenPadWnd::Save`
- 内容: `WriteFile` の戻り値を見ない。`CREATE_ALWAYS` で元の内容を消してから書くため、ディスク満杯やネットワーク切断で中身を失っても「保存済み」になる。コード上の確認のみで、実際の書き込み失敗は再現していない。
- 修正案: 失敗を記録して `Save` でエラー表示し、変更フラグを残す。できれば一時ファイルに書いてから置き換える。

### 8. 入力末尾を越える読み取り(中・クラッシュ) — 修正済み (2026-12-28)
- 対応: 下記の全箇所に範囲確認を追加。全 27 文字コードのランダム入力テストで末尾越えが 0 件になり、対象外の 22 文字コードは復号結果が修正前と一致することを確認。
- 内容: ファイルサイズが 4096 の倍数だと、末尾の次のページが無効なためアクセス違反で落ちる。最大でも数バイトの読み取りで、書き込みは起きない。
- 場所:
  - `rBasicUTF::ReadBuf`(387 行): 末尾が CR のとき `Eof()` を見ずに `PeekC()`。ISO-8859-1, UTF-16/32 など。通常のファイルでも起きる(CR 改行の UTF-16 など)。
  - `rUtf1` / `rUtf9` / `rUtfOFSS` / `rUtfEBCDIC` の `PeekC`: 途中で切れた複数バイト文字。
  - `rUtf7::fillbuf`(752 行): `Max(int(fb-fe),8)` は `Min(fe-fb,8)` の誤り。
  - `rSCSU::GetChar`(857 行): `fb+skip>fe` は `>=` の誤り。
  - `rIso2022::ReadBuf`(1664 行): `p==fe` で `*p` を読む。
  - `CharNextGB18030`(1204 行): `p[2]`, `p[3]` を範囲確認なしで読む。
- 影響: 自動判定で開く細工ファイル(UTF-7 / UTF-9 の BOM 付き 4096 バイト)と、CR で終わる 4096 バイトの UTF-16 ファイルで、GreenPad.exe が落ちることを確認。

### 9. 空または `+` だけのファイルを UTF-7 で開くと暴走(中・クラッシュ) — 修正済み (2026-12-28)
- 対応: `rest` の初期値を 0 に変更。
- 場所: `rUtf7`(初期値 `rest = -1`、719-789 行)
- 内容: 復号する文字がないと `rest` が負のまま `Eof()` が偽になり、`buf[]` より前のメモリを読み続ける。`-c65000` 指定で GreenPad.exe が落ちることを確認。自動判定では起きない。
- 修正案: `rest` の初期値を 0 にする。

### 10. 軽微(低) — 未修正(コード上の確認のみ)
- `PeekC()` が状態を変える形式(UTF-1/9/SCSU/BOCU-1 など)で、読み込み区切りの直前が CR だと次の文字が欠ける可能性がある。
- `SCSU_slide` が静的変数で、前に開いたファイルのウィンドウ設定が次のファイルに残る。
- `chardetAutoDetection` は `handleData` 失敗時に `destroy` を呼ばない(リーク)。
- `MLangAutoDetection` は `DetectInputCodepage` の戻り値を見ずに結果配列を使う。

### 問題が見つからなかったもの
- 出力バッファへの書き込み超過はテスト中に一度も起きなかった。
- UTF-8, Shift_JIS, GBK, Big5, UHC, Johab, CNS, cp1252, BOCU-1 では末尾越えの読み取りも検出されなかった。

## 確認済みで問題なしとしたもの
- 外部フィルターで任意コマンドが実行されるのは仕様(`docs/external-filter-spec.md`)。INI の `FilterHistory`/`FilterPin` はダイアログに表示されるだけで、OK 押下まで実行されない。
- `on_openselection` の URL 起動は `http(s)`/`ftp(s)` 接頭辞のみ `ShellExecute` に渡す。ユーザー操作が前提。
- 外部フィルターの一時ファイルは `GetTempFileName` で作成(作成自体は安全)。選択テキストが平文で一時フォルダに残る点は注意(処理後に `DeleteFile` で削除)。
- `BootNewProcess` / `-l` 付き起動の引数はダブルクォートで囲んでいる。パス中の `"` のエスケープは未確認。
- `LangManager::AutoLoad` 内のロケール配列コピー(`normalized`, `reduced`, `langOnly`)は `LOCALE_NAME_MAX_LENGTH` 以内に収まるよう見える。

## 今後の点検候補(優先度順)
1. (実施済み) `kilib/textfile.cpp` — 上記「追加点検」を参照。
2. `editwing/ip_text.cpp` の読込バッファ、`kilib/file.cpp` の 32 ビット版サイズ処理。
3. `RSearch.cpp`(自前正規表現)と `PcreSearch.*` — 巨大入力・悪意あるパターンでの処理時間とメモリ。
4. レイアウト(`.lay`)・キーワード(`.kwd`)・INI の解析、`ConfigManager.cpp` の残り。
5. 余裕があれば `-fsanitize=address,undefined` のビルドと、不正な `.lng` / テキストファイルを使ったファジング。

## 推奨する修正順
項目 1〜5 はすべて修正済み。追加点検分は 6〜9 が修正済み。残りは 10。
