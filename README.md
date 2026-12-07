# Trails from Zero – Menu Speed (ZeroMenuSpeed)

Speeds up the menu open/close animations in **The Legend of Heroes: Trails from Zero** (Steam, PC),
and lets you pick a faster turbo (high speed mode) than the game's 6× limit.
The game's turbo mode does not affect menus; this mod does, without touching anything else.

[日本語の説明は下にあります](#日本語)

- Only menu/window animations get faster (slide-ins, fades)
- Field, battle actions, events, BGM and voices keep their normal speed
- The game executable is not modified; the change is applied in memory at startup
- Raises the turbo factor limit (field and battle) from 6× to 16× by default; pick the factor in the game's own settings
- Speed and individual targets are configurable via an `.ini` file

## Install

1. Download `ZeroMenuSpeed.zip` from [Releases](../../releases).
2. In Steam, right-click the game → **Manage** → **Browse local files**.
3. Copy `xinput9_1_0.dll` and `ZeroMenuSpeed.ini` into that folder (next to the game's `.exe`).
4. Start the game.

A `ZeroMenuSpeed.log` file is written next to the DLL. If its last line reads
`done: 6 menu site(s), 2 turbo setting(s) patched`, the mod is active.

Then open the game's **Settings → Game → Turbo** and raise the field / battle turbo factor.

To uninstall, delete `xinput9_1_0.dll` and `ZeroMenuSpeed.ini`.

## Configuration

`ZeroMenuSpeed.ini`:

| Key | Default | Meaning |
|---|---|---|
| `[General] Enabled` | `1` | `0` disables the mod without removing the DLL |
| `[Speed] Multiplier` | `2.5` | Animation speed multiplier (0.25–10). `1.0` = original speed |
| `[Targets] WindowFade` | `1` | Window fade in/out (shared by most menu windows, including battle menus) |
| `[Targets] CampTop` | `1` | Camp menu slide-in/out |
| `[Targets] CampMenu` | `1` | Camp menu item fade |
| `[Targets] CampSubAnim` | `1` | Camp menu eased sub-animation |
| `[Targets] SystemMenu` | `1` | System / notebook / shop top menus |
| `[Targets] ExtraMenu` | `1` | Extra / record menus |
| `[Turbo] MaxFactor` | `16` | Highest turbo factor offered in the game's settings (game default: 6). `6` or lower keeps the original range. Max 64 |

Very high turbo factors make the game run more update steps per frame, so a slow PC may drop frames.
Events and audio timing at extreme factors are untested.

## Compatibility

Tested with the Steam release of *Trails from Zero*, 64-bit executable built 2024-12-02.
Every patch site is checked byte-for-byte before patching; on another game version the
mismatching sites are skipped and listed in the log, so nothing is written blindly.

## How it works

The game computes a per-frame delta time in milliseconds (a 16-bit value in its frame timer
object). Window and menu animation code reads that value each frame and advances timers,
eased slide positions and fade alpha with it. For example, the camp menu starts its six
entries 30 ms apart and slides each one over 260 ms.

The DLL is a proxy for `xinput9_1_0.dll` (it forwards `XInputGetState` / `XInputSetState`
to the real system DLL). On load it replaces six `movzx eax, word ptr [reg+0B0h]`
instructions in menu animation routines with a call to a small stub that returns
`delta × Multiplier`. Because only those reads are changed, the rest of the game keeps
running at its normal speed.

| Address | Routine |
|---|---|
| `0x140284681` | Base window fade (alpha += dt × speed) |
| `0x1401ECA49` | `CCampTopMenu` slide-in/out |
| `0x1401ED8FA` | `CCampMenu` item fade |
| `0x140292769` | Camp menu eased sub-animation |
| `0x1401FBFC5` | System / notebook / shop top menus |
| `0x1401E27FF` | Extra / record menus |

### Turbo range

The game defines `turboFactorBattle` (default 4) and `turboFactorField` (default 2) as integer
range settings, 2 to 6, created by a static initialiser of the executable. Their maximum is
loaded with `lea r9d, [rdx+imm8]`; the DLL rewrites that `imm8` before the initialiser runs, so
the settings screen offers the higher values. The game uses the value as a plain multiplier
(battle: frame delta × factor; field: update steps × factor).

| Address | Setting |
|---|---|
| `0x140118366` | `turboFactorBattle` maximum |
| `0x140118390` | `turboFactorField` maximum |

## Building from source

Builds on Linux with LLVM; no Windows SDK or C runtime is needed.

```sh
./build.sh            # -> build/xinput9_1_0.dll
./test.sh path/to/game.exe 2.5 16
```

`test.sh` maps the game executable at its image base on Linux, runs the actual patch code,
then executes each generated stub and checks the scaled result. You supply your own copy
of the game executable; it is not part of this repository.

## Disclaimer

This is an unofficial fan mod. It is not affiliated with or endorsed by Nihon Falcom,
NIS America or PH3 Games. Use at your own risk. No game files are distributed here.

---

## 日本語

**英雄伝説 零の軌跡**（Steam版 *Trails from Zero*）で、メニューを開閉するときの
アニメーションを速くするModです。ゲームのターボモードはメニューに効きませんが、
このModはメニューのアニメーションだけを速くします。

- 速くなるのは、メニューやウィンドウのアニメーション（スライド、フェード）だけです
- フィールド、戦闘の行動、イベント、BGM、ボイスの速さは変わりません
- ターボ（ハイスピードモード）倍率の上限を、6倍から16倍（初期値）に引き上げます。倍率はゲームの設定画面で選びます
- ゲームのexeは書き換えません（起動時にメモリ上で変更します）
- 速さや対象の項目は、iniファイルで変更できます

### 導入

1. [Releases](../../releases) から `ZeroMenuSpeed.zip` をダウンロードします。
2. Steamでゲームを右クリックし、「管理」→「ローカルファイルを閲覧」を開きます。
3. `xinput9_1_0.dll` と `ZeroMenuSpeed.ini` を、exeと同じフォルダにコピーします。
4. ゲームを起動します。

同じフォルダにできる `ZeroMenuSpeed.log` の最後の行が
`done: 6 menu site(s), 2 turbo setting(s) patched` なら、Modは有効になっています。
そのあと、ゲームの設定画面（ゲーム → ターボ）で、フィールドと戦闘のターボ倍率を上げてください。

外すときは、追加した2つのファイルを削除してください。

### 設定

`ZeroMenuSpeed.ini` の `Multiplier` で倍率を変えられます（初期値 2.5、1.0 で元の速さ）。
`[Targets]` の各項目を `0` にすると、その部分は元の速さのままになります。
戦闘中のメニューのフェードも速くしたくない場合は、`WindowFade=0` にしてください。
`[Turbo]` の `MaxFactor` で、設定画面で選べるターボ倍率の上限を変えられます（初期値 16、最大 64、6以下で元の範囲）。
倍率を大きくするほど1フレームあたりの処理が増えるため、PCによってはカクつくことがあります。

### 注意

非公式のファンメイドModです。日本ファルコム、NIS America、PH3 Gamesとは関係ありません。
ご利用は自己責任でお願いします。このリポジトリにゲームのファイルは含まれていません。
