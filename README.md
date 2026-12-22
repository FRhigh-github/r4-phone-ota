# R4 Phone OTA

UNO R4 WiFi のプログラムを、スマホだけで無線で書き換える仕組み。Arduino Cloud は使わない。

スマホでコードを編集 → GitHub が自動でビルド → ボードのページで「書き込む」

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

1. スマホを R4 と同じ Wi-Fi につなぐ。
2. 起動時に LED マトリクスに流れる IP アドレスをブラウザで開く。
3. 「コードを編集」で `robot.ino` を直して Commit する。
4. ページに戻って「最新を確認」→ PIN を入れて「書き込む」。

## 注意

- リポジトリは公開なので、コードに Wi-Fi のパスワードなどを書かない（Wi-Fi 設定と PIN はボードの中に保存される）。
- `PhoneOTA.begin()` と `PhoneOTA.poll()` は消さない。
- 自分のプログラムが固まったら、リセットして IP が流れ終わった直後の8秒間に「書き込む」を押す。
- EEPROM の先頭 128 バイトは設定の保存に使っている。
- 大学のような、ユーザー名も必要な Wi-Fi では使えない。スマホのテザリングなら使えることがある。
- Wi-Fi につながらない時は1分だけ再設定モードになり、その後は無線なしで普通に動く。
