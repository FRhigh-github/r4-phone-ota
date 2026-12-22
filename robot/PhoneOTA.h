#pragma once
#include <Arduino.h>

class PhoneOTAClass {
public:
  void begin();      // Wi-Fi接続 → IPをLEDマトリクスに表示 → 8秒間は更新だけを受け付ける
  void poll();       // loop() の中で毎回呼ぶ
  bool online() const { return _online; }
private:
  bool connect();
  void setupPortal(unsigned long timeoutMs);
  void serve(bool portal);
  bool _online = false;
};
extern PhoneOTAClass PhoneOTA;
