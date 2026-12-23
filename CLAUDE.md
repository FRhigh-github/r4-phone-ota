# R4 Phone OTA

Arduino UNO R4 WiFi のロボットのコード。持ち主はスマホから頼むことが多い。

- 動きを変える依頼では `robot/robot.ino` だけを直す。`PhoneOTA.*` と `web_pages.h` は無線書き込みの仕組みなので、頼まれない限り触らない。
- `PhoneOTA.begin()` と `PhoneOTA.poll()` は消さない。`loop()` を長く止めない（`delay` は短く、待つ時は `millis()`）。
- リポジトリは公開。Wi-Fi のパスワード、トークン、個人情報を書かない。
- 直したら、頼まれなくてもコミットしてプッシュする。`main` に送れなければ `claude/` で始まるブランチでよい（ビルドが通れば自動で `main` に入る）。プルリクエストは要らない。
- GitHub Actions の `build` が成功したか確かめてから、「ボードのRESETを1回押すと書き込みます」と伝える。失敗したら直してもう一度送る。
