// ここがスマホから編集するファイル。
// ピン A5 は書き込みスイッチが使う。
// PhoneOTA の2行(★)だけは消さないこと。消すと次から無線で書き込めなくなる。
#include "PhoneOTA.h"

void setup() {
  PhoneOTA.begin();   // ★ いちばん最初に呼ぶ
  pinMode(LED_BUILTIN, OUTPUT);
}

void loop() {
  PhoneOTA.poll();    // ★ 毎回呼ぶ (長い delay や無限ループは避ける)

  // --- ここから自分のプログラム ---
  static unsigned long last = 0;
  if (millis() - last >= 500) {
    last = millis();
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
  }
}
