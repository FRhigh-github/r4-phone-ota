# R4 Phone OTA

UNO R4 WiFi のプログラムを、スマホだけで無線で書き換える仕組み。Arduino Cloud は使わない。

スマホでコードを直す → GitHub が自動でビルド → ボードのスイッチを長押し

## 最初の1回だけ（PC）

1. GitHub で `r4-phone-ota` という名前の **Public** リポジトリを作り、このフォルダの中身を全部入れる（`.github` フォルダも忘れずに）。
   名前を変えるなら `robot/build_info.h` の `OTA_REPO` も直す。
2. GitHub の Actions タブで `build` が緑になるのを待つ。
   権限エラーなら Settings → Actions → General → Workflow permissions を「Read and write」にする。
3. Arduino IDE のライブラリマネージャで `ArduinoGraphics` を入れる。
4. IDE の Tools → Firmware Updater で R4 WiFi の Wi-Fi ファームウェアを最新にする（0.5.0 以上が必要）。
5. `robot/robot.ino` を開き、USB で書き込む。
6. スマホの Wi-Fi で `R4-Setup`（パスワード `phoneota`）につなぎ、`http://192.168.4.1` を開く。
   家の Wi-Fi（2.4GHz）と、自分で決めた更新用 PIN を入れて保存する。

## 2回目から（スマホ）

1. テザリングをオンにする（R4 の電源は先に入っていてよい。裏で接続を試し続ける）。
2. `http://172.20.10.10` を開く。ホーム画面に追加しておくと1タップで開ける。
   iPhone のテザリング以外では、起動時に LED に流れるアドレスを開く。
3. コードを直す。やり方は2つ。
   - Claude に「もっと速く点滅させて」のように頼む。
   - [スマホ用エディター](https://frhigh-github.github.io/r4-phone-ota/) で `robot.ino` を直して「保存」を押す。
4. ビルドができたら、A5 と GND の間のスイッチを2秒長押しする。LED に `GET` → `UP` と出て、書き込んで再起動する。
   スイッチがなければ、ページの「書き込む」を押す。PIN は1回成功すると、そのブラウザが覚える。

LED に `NO WIFI` と出たらテザリングを確かめる。`ERR` と出たら書き込まずに前のまま動く。
書き込みが始まると全部のピンが入力になる（モーターなどを止めるため）。

Wi-Fi は2つまで登録できる。ページの「Wi-Fiを追加」から入れる。

## 注意

- リポジトリは公開なので、コードに Wi-Fi のパスワードなどを書かない（Wi-Fi 設定と PIN はボードの中に保存される）。
- `PhoneOTA.begin()` と `PhoneOTA.poll()` は消さない。
- 自分のプログラムが固まったら、スイッチを押したままリセットする。Wi-Fi につながると書き込みが始まる。
- EEPROM の先頭 256 バイトは設定の保存に使っている。
- 大学のような、ユーザー名も必要な Wi-Fi では使えない。スマホのテザリングなら使えることがある。
- Wi-Fi を設定し直したいのにつながらない時は、スイッチを押したまま（または A5 と GND を線でつないで）リセットすると `R4-Setup` が出る。
