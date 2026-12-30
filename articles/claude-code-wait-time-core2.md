---
title: "仕様を知らないM5Stack Core2を、Claude Codeに任せて「待たせ時間」計測端末にした"
emoji: "⏱️"
type: "tech"
topics: ["m5stack", "claudecode", "esp32", "platformio", "ble"]
published: false
---

Claude Codeは、PCの外につないだ機器のプログラミングや動作確認を、どこまでできるのでしょうか。それを知りたくて、仕様をまったく知らないM5Stack Core2をUSBでつなぎ、仕様の確認から実装まで任せてみました。

![キーボードの上に置いたM5Stack Core2。画面に「終わりました 指示待ち」と出ている](/images/claude-code-wait-time-core2/photo.png)
*完成した端末。作業が終わると、次の指示を待たせている時間を数え始める*

題材に選んだのは、**Claude Codeを待たせている時間を知らせて測る端末**です。作業を任せて別のことをしていると、許可待ちで止まっていたり、とっくに終わっていたりすることに気づけないためです。

![作業中、確認待ちなどの4つの画面](/images/claude-code-wait-time-core2/screens.png)
*左上から、接続待ち、待機、作業中、確認待ち。数値は見本*

結果として、プログラムの実装はすべてAIでできました。この記事では、環境構築から、Bluetoothでの接続、待ち時間の計測、実測値の確かめ方までと、AIと人の分担をまとめます。

## できること

| 状態 | 画面 | 音と振動 |
|---|---|---|
| 作業中 | 動いているセッション数 | なし |
| 確認待ち | 今回の待ち時間を大きく表示 | 3秒続いたら音と振動。触れるまで30秒ごとに繰り返す |
| 完了 | 「終わりました」と、そこからの経過時間 | 短い音 |
| 待機 | 時計と、指示を待たせている時間 | なし |

画面の下には、今日の「確認待ち」(許可を求めて止まっている時間)と「指示待ち」(次の指示を待っている時間)の、合計、回数、最長が表で出ます。裏返すと、音が止まって画面も消えます。

スマホのClaudeアプリにも通知と承認の機能があるので、そこでは競わないことにしました。**承認はスマホかPC、Core2は常時表示と計測**という分担です。小さい画面では内容を確かめきれず、危険な操作を誤って許可しかねないため、Core2に許可ボタンは付けていません。

## しくみ

Claudeのデスクトップアプリには、開発者モードで使える「Hardware Buddy」という機能があります。セッションの状態をBluetooth(BLE)で機器に送るもので、[通信の仕様が公開されています](https://github.com/anthropics/claude-desktop-buddy/blob/main/REFERENCE.md)。

```mermaid
flowchart LR
  A[Claude Code] --> B[Claudeデスクトップアプリ]
  B -- "BLE(暗号化)でJSON" --> C[M5Stack Core2]
  C --> D[画面・音・振動]
  C --> E[待ち時間の記録]
```

PC側に自作のプログラムは要らず、Core2にWi-Fiのパスワードを入れる必要もありません。

:::message
Hardware Buddyは開発者向けの機能です。今後、仕様が変わる可能性があります。この記事の内容は、2026年12月30日にClaudeデスクトップアプリ 20.3155.2 で確かめたものです。
:::

## 用意するもの

| もの | この記事で使ったもの |
|---|---|
| M5Stack Core2 | v1.1 |
| PC | Mac mini(macOS 26.6.2) |
| Claudeデスクトップアプリ | 20.3155.2 |
| PlatformIO Core | 6.2.0 |
| esptool | 5.7.0 |

最初の版はWindowsで作り、途中からMacに移しました。以下の手順はMacのものです。

## 環境構築

### 1. ツールを入れる

```bash
brew install platformio esptool
```

### 2. Core2を確認する

USBでつなぎ、ポートとチップを調べます。`flash-id`は情報を読むだけで、書き込みはしません。

```bash
ls /dev/cu.usbserial-*
esptool --port /dev/cu.usbserial-XXXX flash-id
```

```text
Chip type:          ESP32-D0WDQ6-V3 (revision v3.1)
Crystal frequency:  40MHz
Detected flash size: 16MB
```

Core2は、版によって電源ICが違います。同じI2Cアドレス(0x34)なのにレジスタの意味が違うので、直接操作するコードは使い回せません。

| 版 | 電源IC | レジスタ0x03の値 | 電源ランプ |
|---|---|---|---|
| Core2 | AXP192 | 0x03 | 緑 |
| Core2 v1.1 | AXP2101 | 0x4A | 青 |

手元の実機は0x4Aだったので、v1.1と確定できました。[M5Unified](https://github.com/m5stack/M5Unified)を使えば、この違いはライブラリが吸収してくれます。

### 3. コードを取得して書き込む

ソースコードはGitHubで公開しています。

https://github.com/Jun-kaneko/m5core2_002

```bash
git clone https://github.com/Jun-kaneko/m5core2_002.git
cd m5core2_002
```

PlatformIOの主な設定は次のとおりです。

```ini:platformio.ini
[env:m5stack-core2]
platform = espressif32@6.12.0
board = m5stack-core2
framework = arduino
upload_speed = 230400
monitor_speed = 115200
board_build.partitions = default_16MB.csv
build_flags =
    -DBOARD_HAS_PSRAM
lib_deps =
    m5stack/M5GFX@0.3.2
    m5stack/M5Unified@0.3.2
    h2zero/NimBLE-Arduino@2.6.1
    bblanchon/ArduinoJson@7.4.3
```

`upload_speed`を遅めにしたのは、手元のMacで460800bpsの読み取りが失敗したためです。

```bash
pio run -t upload
```

手元では、最初のビルドが約2分、書き込みも約2分でした。

書き込み先のポート(PCから見た機器の接続口)は、通常は自動で選ばれます。Arduinoなど、ほかの機器も同時につないでいると、そちらが選ばれることがあります。その場合は、Core2のポートを指定します。

```bash
pio run -t upload --upload-port /dev/cu.usbserial-XXXX
```

:::message alert
書き込むと、Core2に今入っているソフトは上書きされます。残したい場合は、先に`esptool`の`read-flash`で保存してください。
:::

## Claudeアプリとつなぐ

1. 「ヘルプ > トラブルシューティング > 開発者モードを有効化…」を選ぶ
2. 「開発者 > Hardware Buddy を開く」で「接続」を押し、`Claude-Core2`を選ぶ
3. Core2の画面に出た6桁の番号を入力する

![Hardware Buddyの画面。Claude-Core2が接続済み・暗号化済みと表示されている](/images/claude-code-wait-time-core2/hardware-buddy.png =500x)
*「接続済み・暗号化済み」と出れば成功。電池の残量もCore2から届いている*

一度つなげば、Core2を再起動しても自動でつながり直します。

BLEには会話の一部も流れるため、暗号化とペアリングは最初から入れました。番号は毎回変え、画面にだけ出します。

## 届くデータ

状態が変わるたびと10秒ごとに、改行区切りのJSONが届きます。使うのは件数だけです。

```json
{"total": 13, "running": 1, "waiting": 0}
```

| 項目 | 意味 |
|---|---|
| `total` | セッションの総数 |
| `running` | 動いているセッションの数 |
| `waiting` | 許可を待っているセッションの数 |

実際に試すと、仕様書だけではわからないことがありました。

- 確認待ちの間は`running`も1のままです。`waiting`を先に見ないと「作業中」と誤判定します。
- 仕様書にある`prompt`(ツール名など)は、試した確認待ちでは届きませんでした。そのため、何の確認かは画面に出していません。
- 「完了」を示す項目はありません。`running`が0に戻ったことで判断します。

```cpp:DeviceState.h(抜粋)
if (waiting > 0 || running > 0) {
  _busy = true;
  _done = false;
  return waiting > 0 ? State::Waiting : State::Working;
}
if (_busy) {  // 動いていたものが止まった = 完了
  _busy = false;
  _done = true;
  _doneAt = now;
}
```

## 2種類の「待たせ時間」を測る

Claude Codeが止まって人を待つ場面は、2つあります。

- **確認待ち:** 作業の途中で「このコマンドを実行してよいですか」と許可を求め、返事を待っている
- **指示待ち:** 頼んだ作業が終わり、次の指示を待っている

最初は、確認待ちだけを測っていました。ところが、Claude Codeを自動モードで使うと、許可を求められることがほとんどありません。これでは、測るものがほぼなくなってしまいます。

一方、指示待ちは自動モードでも起きます。たとえば、作業が終わったことに10分間気づかなければ、Claude Codeは次の指示を10分間待つことになります。これも「待たせている時間」なので、確認待ちとは別に測ることにしました。

それぞれ、届いた件数から次のように判定します。

| 種類 | 始まり | 終わり |
|---|---|---|
| 確認待ち | `waiting`が1以上になる | `waiting`が0に戻る |
| 指示待ち | 全セッションが止まる | どれかが動き出す |

![完了の画面。指示待ち45秒と表示](/images/claude-code-wait-time-core2/done.png =400x)
*作業が終わると、指示待ちの計測が始まる(数値は見本)*

指示待ちの本体は、これだけです。

```cpp:IdleTracker.h(抜粋)
bool update(int running, int waiting, uint32_t now) {
  const bool busy = running > 0 || waiting > 0;
  if (!busy && !_seenBusy) return false;  // 一度作業を見るまでは測らない
  _seenBusy = true;
  return _wait.update(busy ? 0 : 1, now) && _wait.lastMs() >= kMinMs;
}
```

迷ったのは、測れないときの扱いです。

- **途中で切断したとき:** 長さがわからないので「不明」として回数だけ数え、合計には入れません。
- **つないだ時点で止まっていたとき:** 指示待ちなのか、使っていないだけなのか区別できないので、測りません。
- **30分を超える指示待ち:** 席を外していたとみなし、合計から外します。記録には残します。30分は仮の値です。

記録は1回12バイトで、始まりの時刻、長さ、種類、チェックサムを本体に保存します。合計だけでなく1回ずつ残すのは、あとで中央値を比べるためです。

## 正しく測れているか

Core2が計った時間が合っているかを、PC側に残る別の記録で答え合わせしました。

- **Core2の計測:** Core2の中のプログラムが計り、本体に保存した時間
- **PCの履歴から計算:** Claude Codeは、会話のやり取りを時刻付きのファイルでPCに保存しています(`~/.claude/projects/`の中)。そこから「Claudeの最後の応答」と「次に自分が送った指示」の時刻を取り出し、差を計算した時間

実際に起きた4回の指示待ちを比べた結果です。

| 指示待ち | Core2の計測 | PCの履歴から計算 | 差 |
|---|---|---|---|
| 1回目 | 67.7秒 | 71.3秒 | -3.6秒 |
| 2回目 | 14.5秒 | 18.2秒 | -3.7秒 |
| 3回目 | 83.6秒 | 87.0秒 | -3.4秒 |
| 4回目 | 57.2秒 | 61.5秒 | -4.3秒 |

待ちが終わった時刻は、4回とも約1秒以内で合いました。一方、待ちが始まった時刻はCore2のほうが約3秒遅く、毎回少し短めに出ます。応答が終わったあとも、アプリが数秒「作業中」と数えているためと推測しています。

確認待ちは、Windowsで1回だけ比べました。Core2の計測が55.76秒、PCの履歴から計算した時間が55.61秒でした。

![実機の画面。今日の確認待ちと指示待ちの合計が出ている](/images/claude-code-wait-time-core2/live.png =400x)
*実際に使っているときの画面*

**測れないものもあります。** 届くのは件数だけなので、ほかのセッションが動いている間は、終わったセッションの指示待ちを測れません。実際、PCの履歴では約8分空いていたのに、Core2の計測が59.7秒だったことがありました。席を外していた時間が混ざることも避けられません。

## 実機なしで確かめる工夫

- **判定と計測は、PC上でテストする。** JSONの解釈や時間の計算を画面やBLEから切り離し、`pio test -e native`で27件のテストを動かしています。
- **画面は、シリアルでPCに送ってPNGにする。** この記事の画面画像も、写真ではなく実機の画面データです。文字のはみ出しにもすぐ気づけます。

## ハマった点

:::details statusへの応答は、使わない項目も必要
アプリは機器に状態を尋ねてきます。`stats`などの数値がそろっていないと、応答全体が拒否されました。使わない項目も0で返して解決しました。
:::

:::details 通知の購読にも暗号化を求める
NimBLEは標準で、通知の購読を暗号化なしで許します。暗号化の完了前にデータが流れ始めるのを防ぐため、購読にも暗号化を求める設定にしました。
:::

:::details OSの設定画面からペアリングしない
Windowsでは、OSの設定画面からペアリングしたと思われる状態で、つながっても約4秒で切れ、データが届きませんでした。Hardware Buddyの画面からつなぎます。
:::

:::details WindowsでCore2が見つからない
Bluetoothマウスをつないでいる間、PCのスキャンがほとんど働きませんでした。マウスの電源を切るとつながり、あとで戻しても接続は続きました。Core2の発信間隔を20〜30msに短くすると、見つかりやすくなりました。原因の特定まではできていません。
:::

:::details シリアルポートを開くと再起動する
ログを見ようとポートを開くとCore2が再起動し、測りかけの待ちが失われます。計測中は開かないようにしています。
:::

## 似た作品

Core2でClaude Codeとつながる作品は、ほかにもあります。

- [anthropics/claude-desktop-buddy](https://github.com/anthropics/claude-desktop-buddy): 公式の作例。M5StickC Plus向け
- [Claude Hardware Buddy on the M5Stack Core2](https://joe.blog.freemansoft.com/2026/11/claude-hardware-buddy-on-m5stack-core2.html): Core2とMicroPythonで、状態の表示と許可
- [ericfriedman/permitter](https://github.com/ericfriedman/permitter): Core2とWi-Fiで、状態の表示と許可・拒否
- [verylowfreq/m5stack_claudecode_approval_console](https://github.com/verylowfreq/m5stack_claudecode_approval_console): Core2 for AWSで承認・拒否。説明は日本語と英語
- [vilaksh01/Owly-Bot](https://github.com/vilaksh01/Owly-Bot): Core2で動く多機能な卓上ペット。AIが返事を待っていることも知らせる

今回の端末は、許可の操作は付けずに、待たせた時間の計測に絞っています。

## AIとの進め方

はじめの疑問「外部の機器をどこまで扱えるか」の答えは、次のようになりました。

| Claude Codeができたこと | 人がやったこと |
|---|---|
| USB機器の検出と、チップや電源ICの特定 | 何を作るかの決定 |
| 実装、テスト、ビルド、書き込み | アプリの開発者モードの設定とペアリング |
| 起動ログと画面データの取得、表示の確認 | 音、振動、タッチ、裏返しの確認 |
| 計測値と履歴の照合 | 写真の撮影 |

**よかったこと:** Core2の仕様をまったく知らなくても、AIが機器の仕様を確認し、プログラムの実装まですべてAIでできました。画面も実機からデータとして取り出せるので、文字の配置まで自分で確かめてくれます。

**困ったこと:** Bluetoothの接続がうまくいかず、試行錯誤しました。「ハマった点」のうち、暗号化、ペアリング、機器が見つからない問題がこれにあたります。それでも、最終的にはAIで実装までできました。

この記事の下書きもClaude Codeと作り、内容は自分で確認しています。

## まとめと次にやること

- 公開されているBLEの仕様だけで、Claude Codeの状態を卓上の端末に出せました。
- 確認待ちに加えて指示待ちも測ると、自動モードでも待たせ時間が見えるようになりました。

次は、記録だけする期間と通知も使う期間を数日ずつとり、待たせ時間が本当に減るかを比べます。電池の持ちと、Macのスリープからの復帰も確かめる予定です。

## 使ってみた感想

スマホ版のリモート機能でもPC側のClaude Codeを操作できますが、いちいちスマホを見なくても指示待ちだとわかるのは便利です。気がかりなのは、電池がどれだけもつかわからないことです。

この端末を使い続けるかというと、正直なところ微妙です。それでも、ここまでAIでできるのかという驚きがあり、勉強になりました。
