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

1. テザリングをオンにする（R4 の電源は先に入っていてよい。裏で接続を試し続ける）。
2. `http://172.20.10.10` を開く。ホーム画面に追加しておくと1タップで開ける。
   iPhone のテザリング以外では、起動時に LED に流れるアドレスを開く。
3. 「コードを編集」で `robot.ino` を直して Commit し、ページに戻る（自動で確認が始まる）。
4. 「書き込む」を押す。PIN は1回成功すると、そのブラウザが覚える。

Wi-Fi は2つまで登録できる。ページの「Wi-Fiを追加」から入れる。

## 注意

- リポジトリは公開なので、コードに Wi-Fi のパスワードなどを書かない（Wi-Fi 設定と PIN はボードの中に保存される）。
- `PhoneOTA.begin()` と `PhoneOTA.poll()` は消さない。
- 自分のプログラムが固まったら、リセットして IP が流れ終わった直後の8秒間に「書き込む」を押す。
- EEPROM の先頭 256 バイトは設定の保存に使っている。
- 大学のような、ユーザー名も必要な Wi-Fi では使えない。スマホのテザリングなら使えることがある。
- Wi-Fi を設定し直したいのにつながらない時は、A5 と GND を線でつないでリセットすると `R4-Setup` が出る。
