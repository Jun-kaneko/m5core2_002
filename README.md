# Claude Codeの「待たせ時間」を測るM5Stack Core2端末

Claude Codeが許可や次の指示を待っている時間を、M5Stack Core2に表示し、音と振動で知らせて記録します。

![画面の見本](images/claude-code-wait-time-core2/screens.png)

## しくみ

Claudeデスクトップアプリの開発者向け機能「Hardware Buddy」から、[公開されているBLEの仕様](https://github.com/anthropics/claude-desktop-buddy/blob/main/REFERENCE.md)で状態を受け取ります。通信は暗号化します。Core2から許可や拒否はしません。

- **確認待ち:** 許可を求めて止まっている時間
- **指示待ち:** すべてのセッションが止まってから、どれかが動き出すまでの時間

## 使い方

M5Stack Core2 v1.1とmacOSで動作を確認しています(2026-12-30、Claudeデスクトップアプリ 20.3155.2)。ほかの版のCore2では未確認です。

書き込むと、Core2に今入っているソフトは上書きされます。

```bash
brew install platformio
pio run -t upload
```

1. Claudeアプリで「ヘルプ > トラブルシューティング > 開発者モードを有効化…」を選ぶ
2. 「開発者 > Hardware Buddy を開く」で「接続」を押し、`Claude-Core2` を選ぶ
3. Core2の画面に出た6桁の番号を入力する

| 操作 | 動き |
|---|---|
| 画面に触れる | 鳴っている通知を止める |
| 裏返す | 音と画面を消す |
| 画面の下の左の丸 | 音の大きさを変える |
| 画面の下の右の丸 | 振動の強さを変える |
| 画面の下の中央の丸を2秒押す | 記録モード(画面と音を消して記録だけする)の切り替え |

ポートを固定するときは、`platformio_local.ini`(Git対象外)に書きます。

```ini
[env]
upload_port = /dev/cu.usbserial-XXXX
```

## テスト

```bash
pio test -e native
```

## 限界

- 届くのは件数だけなので、ほかのセッションが動いている間の指示待ちは測れません。
- 30分を超える指示待ちは離席とみなし、今日の合計に入れません(記録には残します)。
- 電池の持ちは未計測です。

設計の経緯は [docs/PLAN.md](docs/PLAN.md)、わかったことは [notes.md](notes.md) にあります。

## ライセンス

[MIT License](LICENSE)
