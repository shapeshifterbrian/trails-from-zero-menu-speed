# ZeroSpeedMod – Trails from Zero

Speeds up the menu open/close animations in **The Legend of Heroes: Trails from Zero** (Steam, PC),
the casino poker minigame and the notebook, and lets you pick a faster turbo (high speed mode)
than the game's 6× limit.
The game's turbo mode does not affect menus; this mod does, without touching anything else.

[日本語の説明は下にあります](#日本語)

![ZeroSpeedMod settings GUI](docs/settings-gui-en.png)

*Settings GUI (`ZeroSpeedMod Settings.html`), in English or Japanese. Hover over an option to see what it changes.*

- Only menu/window animations get faster (slide-ins, fades)
- Field, battle actions, events, BGM and voices keep their normal speed
- The game executable is not modified; the change is applied in memory at startup
- Speeds up the casino poker minigame (default 3×) and the notebook: page flips, open/close, tab switching (default 2.5×)
- Hides the high speed mode (turbo) indicator in the top right
- Settings GUI: `ZeroSpeedMod Settings.html` edits the ini in your browser, with a description for every option
- Switch the turbo factor while playing with **F6** or the controller's **L3** (default 2× ⇄ 4×), with no sound or on-screen indicator
- Raises the turbo factor limit (field and battle) from 6× to 16× by default; pick the factor in the game's own settings
- Speed and individual targets are configurable via an `.ini` file

## Install

1. Download `ZeroSpeedMod.zip` from [Releases](../../releases).
2. In Steam, right-click the game → **Manage** → **Browse local files**.
3. Copy `xinput9_1_0.dll`, `ZeroSpeedMod.ini` and (optionally) `ZeroSpeedMod Settings.html` into that folder (next to the game's `.exe`).
4. Start the game.

A `ZeroSpeedMod.log` file is written next to the DLL. If its last line reads
`done: 6 menu site(s), 2 turbo setting(s), 2 minigame loop(s), 10 fix(es) patched`, the mod is active.

Then open the game's **Settings → Game → Turbo** and raise the field / battle turbo factor.

To uninstall, delete `xinput9_1_0.dll` and `ZeroSpeedMod.ini`.

Upgrading from the earlier name (ZeroMenuSpeed): an existing `ZeroMenuSpeed.ini` is still read
when there is no `ZeroSpeedMod.ini`, so your settings keep working. You can rename it to
`ZeroSpeedMod.ini` at any time.

## Configuration

Open `ZeroSpeedMod Settings.html` in Edge or Chrome, click **iniを開く** (open) and pick
`ZeroSpeedMod.ini`. Change the options and click **保存** (save): the file is updated in
place, keeping its comments. Hover over an option to see what it does. In browsers without the
File System Access API (Firefox), saving downloads the ini instead. You can also edit
`ZeroSpeedMod.ini` by hand:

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
| `[MiniGame] PokerSpeed` | `3.0` | Casino minigame loop (poker). `1.0` = original speed. Max 10 |
| `[MiniGame] NotebookSpeed` | `2.5` | Notebook loop (page flip, open/close, tabs). `1.0` = original speed. Max 10 |
| `[TurboToggle] Enabled` | `1` | Turbo factor switching with a key / controller button |
| `[TurboToggle] Factors` | `2,4` | Factors to cycle through (2–64, up to 8) |
| `[TurboToggle] Apply` | `field` | `field`, `battle` or `both` |
| `[TurboToggle] Key` | `F6` | Keyboard key (F1–F24, A–Z, 0–9 or `0x..`), only while the game window is in front. Empty = off |
| `[TurboToggle] PadButtons` | `L3` | Controller button(s), e.g. `L3` or `BACK+RB`. Hidden from the game while held. Empty = off |
| `[Display] HideTurboOverlay` | `1` | Hides the high speed mode indicator in the top right |
| `[Fix] ShopNameWindow` | `1` | Fixes a crash when leaving some shops (see below). Keep it on |
| `[Debug] CrashLog` | `1` | Writes `ZeroSpeedMod_crash.log` if the game crashes; no effect otherwise |
| `[Debug] Profile` | `0` | `1` enables the sampling profiler (see below) |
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

### Poker and notebook

Poker and the notebook run their own per-frame loops instead of the field loop, so turbo does
not reach them, and their speed does not depend on the frame rate. Each frame they call a
routine that recomputes the frame timer's time step: `timer+0x24 = frame ms × timer+0x28`,
where `timer+0x28` is a time-scale that is normally `1.0`. The loops' logic advances by
`timer+0x24`.

The DLL redirects the call in each of those two loops to a stub that multiplies `timer+0x28`
by the configured speed for the duration of the call and restores it afterwards. Only those two
loops see the larger time step. For the notebook, the stub also scales the integer frame
milliseconds (`timer+0xB0`, `timer+0xAE`) that its windows use.

| Address | Call site |
|---|---|
| `0x1402E594E` | Casino minigame loop → time-step routine `0x1402CF1C0` |
| `0x1402A5455` | Notebook loop → frame tick routine `0x1402776A0` |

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

### Turbo factor switching

The game reads the turbo factors every frame straight from its settings objects
(`0x1404DBF94` field, `0x1404DBF0C` battle). Pressing the key (checked from a background
thread, only while the game window is in front) or the controller button (seen in the
`XInputGetState` calls the proxy DLL forwards) writes the next factor from the list. The
controller buttons are removed from the state passed to the game while they are held.
Factors are clamped to 2–64, because battle code divides by `factor / 2`.

### Turbo indicator

The indicator's draw routine (`0x14025EF2F`) skips drawing while its fade level is `<= 0`.
That branch is made unconditional, so the indicator is never drawn; the skipped block only
prepares arguments for the two draw calls.

### Shop crash fix

`CShopNameWindow` (draw routine `0x1402CC300`) reads the opacity (`+0x13C`) of a neighbouring
shop window so that the shop name fades with it. In several shop states it reads that window
without checking that it still exists; other states do check. With faster fades the window
can already be gone when the name is drawn, and leaving the exchange shop or the orbment
modification shop crashed the game. The nine unchecked reads
(`movss xmm0, [rcx+0x13C]`) are redirected to a stub that substitutes a zero-filled dummy
window when the pointer is null, so the name is simply not drawn for that frame.

### Crash log

With `[Debug] CrashLog=1` a vectored exception handler appends access violations and similar
fatal exceptions to `ZeroSpeedMod_crash.log`: the faulting address and module, the
registers, and the exe return addresses on the stack. It never handles the exception, so the
game behaves exactly as without it.

### Profiler

`[Debug] Profile=1` starts a sampling profiler that was used to find the poker and notebook
loops. About once per millisecond it suspends the game's main thread, records the instruction
pointer and the return addresses on its stack, and resumes it. While the thread is suspended it
only reads memory, so it cannot deadlock the game. Press **F5**, **F6** or **F7** once to start a
labelled recording and the same key again to append the counts to `ZeroSpeedMod_profile.log`.

## Building from source

Builds on Linux with LLVM; no Windows SDK or C runtime is needed.

```sh
./build.sh            # -> build/xinput9_1_0.dll
./test.sh path/to/game.exe 2.5 16   # menu multiplier, turbo max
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
- カジノのポーカー（初期値 3倍）と手帳（ページめくり・開閉・タブ切り替え、初期値 2.5倍）を速くします
- ターボ（ハイスピードモード）倍率の上限を、6倍から16倍（初期値）に引き上げます。倍率はゲームの設定画面で選びます
- 画面右上のハイスピードモード（ターボ）の表示を消します
- 設定画面（`ZeroSpeedMod Settings.html`）で、すべての項目をブラウザから変更できます
- **F6** キーかコントローラーの **L3** で、プレイ中にターボ倍率を切り替えられます（初期値 2倍 ⇄ 4倍、音や表示はなし）
- ゲームのexeは書き換えません（起動時にメモリ上で変更します）
- 速さや対象の項目は、iniファイルで変更できます

### 導入

1. [Releases](../../releases) から `ZeroSpeedMod.zip` をダウンロードします。
2. Steamでゲームを右クリックし、「管理」→「ローカルファイルを閲覧」を開きます。
3. `xinput9_1_0.dll` と `ZeroSpeedMod.ini` を、exeと同じフォルダにコピーします。
4. ゲームを起動します。

同じフォルダにできる `ZeroSpeedMod.log` の最後の行が
`done: 6 menu site(s), 2 turbo setting(s), 2 minigame loop(s), 10 fix(es) patched` なら、Modは有効になっています。
そのあと、ゲームの設定画面（ゲーム → ターボ）で、フィールドと戦闘のターボ倍率を上げてください。

旧名（ZeroMenuSpeed）のときの `ZeroMenuSpeed.ini` も、`ZeroSpeedMod.ini` がなければそのまま読み込まれます。

外すときは、追加した2つのファイルを削除してください。

### 設定

![ZeroSpeedMod 設定画面](docs/settings-gui.png)

`ZeroSpeedMod Settings.html` をゲームフォルダに置いてEdgeかChromeで開き、「iniを開く」で `ZeroSpeedMod.ini` を選ぶと、画面から設定を変えて保存できます。
項目にマウスを乗せると、何が変わるかの説明が出ます。iniを直接編集することもできます。

`ZeroSpeedMod.ini` の `Multiplier` で倍率を変えられます（初期値 2.5、1.0 で元の速さ）。
`[Targets]` の各項目を `0` にすると、その部分は元の速さのままになります。
戦闘中のメニューのフェードも速くしたくない場合は、`WindowFade=0` にしてください。
`[TurboToggle]` で、切り替える倍率（`Factors=2,4`）、対象（`Apply=both`）、キー（`Key=F6`）、コントローラーのボタン（`PadButtons=L3`）を変えられます。
`[Fix]` の `ShopNameWindow=1` は、一部のショップ（交換屋、改造屋など）を出るときに落ちる不具合の修正です。有効のままにしてください。
ゲームが落ちたときは `ZeroSpeedMod_crash.log` に記録されます（`[Debug] CrashLog`）。
`[MiniGame]` の `PokerSpeed` と `NotebookSpeed` で、ポーカーと手帳の速さを変えられます（1.0 で元の速さ、最大 10）。
`[Turbo]` の `MaxFactor` で、設定画面で選べるターボ倍率の上限を変えられます（初期値 16、最大 64、6以下で元の範囲）。
倍率を大きくするほど1フレームあたりの処理が増えるため、PCによってはカクつくことがあります。

### 注意

非公式のファンメイドModです。日本ファルコム、NIS America、PH3 Gamesとは関係ありません。
ご利用は自己責任でお願いします。このリポジトリにゲームのファイルは含まれていません。
