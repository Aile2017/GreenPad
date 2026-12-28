# キー割り当て(キーマップ)仕様

状態: 実装済み (2026-12-28)。実装は `KeyMap.cpp` / `KeyMap.h` と `GpMain.cpp`。

キーと機能の対応を定義ファイルで変更できるようにする。WordStar の `Ctrl+K S` のような 2 ストロークキーにも対応する。

## 1. 範囲

対象:
- 既存のコマンド(メニュー、アクセラレータの機能)
- カーソル移動・編集キー(現在 `CurEvHandler::on_key()` に固定されているもの)
- 追加機能 5 件(5.3)

対象外:
- WordStar のブロック操作(`Ctrl+K B` / `K` / `C` / `V` など)
- 通常の文字入力、ダイアログ内のキー、`Alt+F` などのメニュー操作
- 3 打以上のキー、記号キー(キーボード配列で位置が変わるため)
- キー割り当ての編集画面

## 2. 定義ファイル

- 場所: `GreenPad.exe` と同じフォルダの `key\<名前>.key`
- 選択: `GreenPad.ini` の共通設定に `KeyMap=<名前>`。空または項目なしなら内蔵の標準割り当てを使う。次の起動から反映
- `<名前>` に使えるのは英数字、`-`、`_` のみ(フォルダの外を指定させない)
- 文字コードは UTF-8(BOM は許容)、256KB まで。`;` または `#` から行末まではコメント
- GreenPad はこのファイルに書き込まない
- 標準と同じ内容の `key\default.key` を同梱する。独自の定義を作るときの元にするためのもので、消したり壊したりしても内蔵の標準割り当てには影響しない

```ini
; キー = 機能名
Ctrl+E   = CursorUp
Ctrl+K S = SaveFile
F6       = None
```

### 2.1 キーの書き方
- 修飾キーは `Ctrl` `Shift` `Alt` を `+` でつなぐ。1 打目と 2 打目は空白で区切る
- キー名: `A`〜`Z`、`0`〜`9`、`F1`〜`F24`、`Enter` `Esc` `Tab` `Space` `Backspace` `Delete` `Insert` `Home` `End` `PageUp` `PageDown` `Up` `Down` `Left` `Right`
- `Delete` は `Del`、`Insert` は `Ins` とも書ける
- キー名と機能名の大文字・小文字は区別しない
- 2 ストロークの 1 打目には `Ctrl` または `Alt` を含むキーか、`F1`〜`F24` だけを使える
- 修飾なし、または `Shift` だけの文字・数字・`Space` は、1 打のキーとして定義できない(文字入力を妨げるため)
- 2 打目には修飾を書かない。書かれていても `Ctrl` と `Shift` は無視する。`Alt` と、取り消しに使う `Esc` は誤りとする

### 2.2 優先順位
1. 内蔵の標準割り当てを読み込む
2. 定義ファイルの行を上から順に適用する。同じキーは後の行が優先
3. `None` はそのキーの割り当てを消す。押しても何も起きなくなる
4. 2 ストロークの 1 打目になったキーの、1 打での割り当ては無効になる(例: `Ctrl+K S` を定義すると、標準の `Ctrl+K` = 行末まで削除は無効)
5. 定義ファイルの中で、同じキーを 1 打の機能と 1 打目の両方に使った場合は誤りとし、1 打の行を無視する

### 2.3 誤りの扱い
- 誤った行だけを無視し、残りは適用する
- 起動時に、ファイル名、行番号、内容をまとめて 1 回だけ表示する(多い場合は先頭の数件と総数)
- 指定したファイルがない場合もその旨を表示し、標準割り当てで起動する

## 3. 2 ストロークの動作
- 1 打目を押すと待機状態になり、ステータスバー左端に `^K` などを表示する。時間制限はない
- 2 打目は `Ctrl` を押したままでも離しても同じ
- `Esc` または未定義のキーで取り消す。そのキーは入力も実行もしない
- ウィンドウの切り替え、マウスのクリック、メニュー操作、IME の変換開始でも取り消す
- `Ctrl` や `Shift` を単独で押しても取り消さない
- キーを押し続けたときの自動の繰り返しは、待機中と 2 打目の直後には無視する
- `Alt` との組み合わせを押すと待機を取り消し、そのキーは通常どおり処理する(メニュー操作など)
- 日本語入力がオンでも、2 打目は IME に渡さずキーとして受け取る。変換中の文字列があるときは、キーマップの処理をせず IME を優先する

## 4. 他の機能との関係
- メニュー右側のキー表示は、実際の割り当てから作る。複数ある場合は、定義ファイルで最初に書かれたもの、なければ標準で最初のもの。割り当てがなければ表示しない
- メニューで選べない状態の機能は、キーでも実行しない(現在と同じ)
- `Delete` メニューには `DeleteChar` のキーを表示する
- 読み取り専用モードの `Q` `Esc` `Space` `Shift+Space` は固定。編集機能はどのキーでも無効。`Ctrl+Q` に割り当てがあるときは、そちらを優先する
- 移動と選択は別の機能名とする。`Shift` を足しても自動では選択にならない
- 検索ダイアログなどの別ウィンドウにフォーカスがあるときは、カーソル操作の割り当ては働かない
- `Ctrl+Alt` の組み合わせは明示的に定義されたときだけ処理する(AltGr での文字入力を妨げないため)

## 5. 機能名

### 5.1 既存のコマンド
| 分類 | 機能名 |
|---|---|
| ファイル | `NewFile` `OpenFile` `ReopenFile` `OpenElevated` `RefreshFile` `SaveFile` `SaveFileAs` `Print` `PageSetup` `SaveAndExit` `DiscardAndExit` `Exit` `QuickExit` |
| 編集 | `Undo` `Redo` `Cut` `Copy` `Paste` `SelectAll` `DateTime` `InsertUnicode` `ExternalFilter` `DeleteToLineEnd` `DeleteToLineStart` `DeleteToFileEnd` `DeleteToFileStart` |
| 検索 | `Find` `FindNext` `FindPrev` `JumpToLine` `TagJump` `SelectionLength` |
| 表示 | `NoWrap` `WrapWidth` `WrapWindow` `ZoomReset` `ZoomIn` `ZoomOut` `ZoomDialog` `ChooseFont` `StatusBar` `LineNumber` `Underline` `ReadOnly` |
| その他 | `Config` `ExternalCommand` `Help` `NextWindow` `PrevWindow` |

### 5.2 カーソル移動・編集(コマンド化するもの)
| 移動 | 選択 |
|---|---|
| `CursorUp` `CursorDown` `CursorLeft` `CursorRight` | `SelectUp` `SelectDown` `SelectLeft` `SelectRight` |
| `WordLeft` `WordRight` | `SelectWordLeft` `SelectWordRight` |
| `LineStart` `LineEnd` `FileStart` `FileEnd` | `SelectLineStart` `SelectLineEnd` `SelectFileStart` `SelectFileEnd` |
| `CursorUp3` `CursorDown3`(3 行ずつ) | `SelectUp3` `SelectDown3` |
| `ScreenTop` `ScreenBottom` | `SelectScreenTop` `SelectScreenBottom` |
| `PageUp` `PageDown` `MatchingBrace` | `SelectPageUp` `SelectPageDown` `SelectMatchingBrace` |

編集: `DeleteChar` `DeleteCharBack` `DeleteWord` `DeleteWordBack` `ToggleInsert` `Indent` `Unindent`

### 5.3 追加機能
| 機能名 | 動作 | 見積もり |
|---|---|---|
| `ScrollUp` / `ScrollDown` | カーソルを動かさずに 1 行スクロール | 既存の `ViewImpl::UpDown()` を呼ぶだけ |
| `ScreenTop` / `ScreenBottom` | 画面の上端・下端の行へカーソルを移動 | 各 10〜20 行。表示位置から移動先を求める |
| `DeleteLine` | カーソルのある行を改行ごと削除。複数行を選択中はその全行(選択が行頭で終わる場合、その行は含めない)。最終行では行の内容だけを削除 | 10〜20 行。1 回の「元に戻す」で戻る |

内蔵の標準割り当てでは、これらにキーを割り当てない。

## 6. 付属の WordStar 風定義 `key\wordstar.key`

| キー | 機能 | キー | 機能 |
|---|---|---|---|
| `Ctrl+E` / `X` | `CursorUp` / `CursorDown` | `Ctrl+Q S` / `D` | `LineStart` / `LineEnd` |
| `Ctrl+S` / `D` | `CursorLeft` / `CursorRight` | `Ctrl+Q E` / `X` | `ScreenTop` / `ScreenBottom` |
| `Ctrl+A` / `F` | `WordLeft` / `WordRight` | `Ctrl+Q R` / `C` | `FileStart` / `FileEnd` |
| `Ctrl+R` / `C` | `PageUp` / `PageDown` | `Ctrl+Q F` / `A` | `Find`(検索・置換は同じダイアログ) |
| `Ctrl+W` / `Z` | `ScrollUp` / `ScrollDown` | `Ctrl+Q Y` | `DeleteToLineEnd` |
| `Ctrl+G` | `DeleteChar` | `Ctrl+Q Delete` | `DeleteToLineStart` |
| `Ctrl+T` / `Y` | `DeleteWord` / `DeleteLine` | `Ctrl+K S` | `SaveFile` |
| `Ctrl+V` | `ToggleInsert` | `Ctrl+K D` / `X` | `SaveAndExit` |
| `Ctrl+L` | `FindNext` | `Ctrl+K Q` | `Exit`(未保存なら確認する) |
| `Ctrl+U` | `Undo` | `Ctrl+K P` | `Print` |
| | | `Ctrl+K A` | `SelectAll`(`Ctrl+A` が使えなくなるため) |

注意点:
- `Ctrl+C` `V` `X` `Z` の意味が変わる。コピーなどは `Ctrl+Insert`、`Shift+Insert`、`Shift+Delete` を使う。`Redo` は `Ctrl+Shift+Z` に割り当てる
- 外部フィルターは `Ctrl+G` が使えなくなるため、`Ctrl+K G` に割り当てる
- 標準の `Ctrl+Shift+E`(保存せずに終了)が `Ctrl+E` の近くに残ると危険なので、`Ctrl+Shift+E` `X` `S` `D` `A` `F` `R` `C` は、対応する `Select...` に割り当てる
- 標準の `Ctrl+Shift+U`(先頭まで削除)と `Ctrl+Shift+K`(末尾まで削除)も、`Ctrl+U` と `Ctrl+K` の近くにあって危険なので、`None` で無効にする

## 7. 実装方針
1. カーソル操作と追加機能に `ID_CMD_*` を割り当て、`GreenPadWnd::on_command()` から呼ぶ
2. 新しいクラス `KeyMap`(`KeyMap.cpp` / `.h`)に、標準割り当ての表、ファイルの読み込み、照合、キーの文字列化をまとめる。STL は使わない。`Makefiles/` の全ビルドファイルに追加する
3. `GreenPadWnd::PreTranslateMessage()` の `TranslateAccelerator()` を `KeyMap` の照合に置き換える。標準の動作に合わせ、実行前に `WM_INITMENU` 相当の更新と、選択不可の確認をする
4. 2 打目の `VK_PROCESSKEY` は `ImmGetVirtualKey()` で元のキーに戻す
5. `CurEvHandler::on_key()` の固定処理は、`KeyMap` へ移した後に外す
6. メニューの表示は、言語ファイルの適用後にタブ以降を置き換える。`.lng` とリソースのキー表記は変更しない
7. 誤り表示の文言を 6 つの言語ファイルすべてに追加する
8. `docs/keybindings.md` を更新する。`F5`(再読み込み)の記載は、以前に割り当てが外されているため削除する

## 8. 受け入れ条件
- `KeyMap` を指定しないとき、全キーの動作が現在と同じ
- 付属の `default.key` の内容が、内蔵の標準割り当てと一致する
- 付属の `wordstar.key` で、6 の表のすべてのキーが働く
- 2 打目を `Ctrl` あり・なし、日本語入力オン・オフの全組み合わせで受け取れる
- 取り消し時に、2 打目の文字が本文に入らない
- 誤った行、長すぎる行、巨大なファイル、存在しないファイルで異常終了しない
- 読み取り専用モードで、どの割り当てでも本文が変わらない
