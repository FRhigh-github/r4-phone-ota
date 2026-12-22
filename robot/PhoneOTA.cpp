// UNO R4 WiFi をスマホのブラウザから更新する仕組み。普段は触らなくてよい。
#include "PhoneOTA.h"
#include "build_info.h"
#include "web_pages.h"
#include "root_ca.h"
#include <WiFiS3.h>
#include <OTAUpdate.h>
#include <EEPROM.h>
#include <ArduinoGraphics.h>
#include <Arduino_LED_Matrix.h>

PhoneOTAClass PhoneOTA;

static const char AP_NAME[] = "R4-Setup";
static const char AP_PASS[] = "phoneota";
static const char OTA_PATH[] = "/update.bin";
static const uint32_t CONFIG_MAGIC = 0x52344F54;

struct Config { uint32_t magic; char ssid[33]; char pass[64]; char pin[17]; };
static Config cfg;
static WiFiServer server(80);

static ArduinoLEDMatrix matrix;

static void showText(const char *s) {
  static bool ready = false;
  if (!ready) ready = matrix.begin();
  matrix.beginDraw();
  matrix.stroke(0xFFFFFFFF);
  matrix.textScrollSpeed(60);
  matrix.textFont(Font_5x7);
  matrix.beginText(0, 1, 0xFFFFFF);
  matrix.print("  ");
  matrix.print(s);
  matrix.print("  ");
  matrix.endText(SCROLL_LEFT);
  matrix.endDraw();
}

// ---- HTTP ----
static void sendChunked(WiFiClient &c, const char *p) {
  size_t left = strlen(p);
  while (left) {
    size_t n = left > 512 ? 512 : left;
    if (c.write((const uint8_t *)p, n) != n) return;
    p += n; left -= n;
  }
}

static void reply(WiFiClient &c, const char *status, const char *type, const char *body) {
  String h = String("HTTP/1.1 ") + status + "\r\nContent-Type: " + type +
             "; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
             String((unsigned)strlen(body)) + "\r\n\r\n";
  sendChunked(c, h.c_str());
  sendChunked(c, body);
}

static int hexVal(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

// "a=1&b=2" から値を取り出す。長すぎる値は拒否する。
static bool formValue(const String &body, const char *key, char *out, size_t cap) {
  String k = String(key) + "=";
  int start = body.startsWith(k) ? 0 : body.indexOf("&" + k);
  if (start < 0) return false;
  if (body[start] == '&') start++;
  size_t n = 0;
  for (unsigned i = start + k.length(); i < body.length() && body[i] != '&'; i++) {
    char ch = body[i];
    if (ch == '+') ch = ' ';
    else if (ch == '%') {
      if (i + 2 >= body.length()) return false;
      int a = hexVal(body[i + 1]), b = hexVal(body[i + 2]);
      if (a < 0 || b < 0) return false;
      ch = (char)(a * 16 + b);
      i += 2;
    }
    if (n + 1 >= cap) return false;
    out[n++] = ch;
  }
  out[n] = 0;
  return true;
}

static bool readLine(WiFiClient &c, String &line, unsigned long deadline) {
  line = "";
  while ((long)(deadline - millis()) > 0) {
    int ch = c.available() ? c.read() : -1;
    if (ch < 0) { if (!c.connected()) return false; delay(1); continue; }
    if (ch == '\n') return true;
    if (ch != '\r' && line.length() < 200) line += (char)ch;
  }
  return false;
}

// ---- 更新 ----
static void rebootAfterFailure(OTAUpdate &ota, const char *step, int code) {
  Serial.print("OTA failed: "); Serial.print(step); Serial.print(" "); Serial.println(code);
  showText((String("ERR ") + step + " " + code).c_str());
  ota.reset();        // Wi-Fi側のマイコンも再起動して、次の更新に備える
  delay(2000);
  NVIC_SystemReset();
}

static void runUpdate(const char *sha) {
  OTAUpdate ota;
  String url = String("https://raw.githubusercontent.com/") + OTA_REPO + "/" + sha + "/firmware.ota";
  Serial.println(url);

  int r = ota.begin(OTA_PATH);
  if (r != OTAUpdate::OTA_ERROR_NONE) rebootAfterFailure(ota, "begin", r);
  r = ota.setCACert(root_ca);
  if (r != OTAUpdate::OTA_ERROR_NONE) rebootAfterFailure(ota, "cert", r);
  int size = ota.startDownload(url.c_str(), OTA_PATH);
  if (size <= 0) rebootAfterFailure(ota, "get", size);

  int got = 0, prev = -1;
  unsigned long moved = millis();
  while ((got = ota.downloadProgress()) < size) {
    if (got < 0) rebootAfterFailure(ota, "dl", got);
    if (got != prev) { prev = got; moved = millis(); }
    if (millis() - moved > 20000) rebootAfterFailure(ota, "timeout", got);
    delay(200);
  }
  r = ota.verify();   // CRCが合わなければ書き込まない
  if (r != OTAUpdate::OTA_ERROR_NONE) rebootAfterFailure(ota, "crc", r);
  r = ota.update(OTA_PATH);   // 成功すると新しいプログラムで再起動する
  if (r != OTAUpdate::OTA_ERROR_NONE) rebootAfterFailure(ota, "write", r);
  delay(10000);
  NVIC_SystemReset();
}

static bool validSha(const char *s) {
  if (strlen(s) != 40) return false;
  for (; *s; s++) if (hexVal(*s) < 0) return false;
  return true;
}

// ---- 本体 ----
void PhoneOTAClass::serve(bool portal) {
  WiFiClient c = server.available();
  if (!c) return;
  unsigned long deadline = millis() + 3000;
  String req, line, body;
  size_t len = 0;
  if (!readLine(c, req, deadline)) { c.stop(); return; }
  while (true) {
    if (!readLine(c, line, deadline)) { c.stop(); return; }
    if (!line.length()) break;
    line.toLowerCase();
    if (line.startsWith("content-length:")) len = line.substring(15).toInt();
  }
  if (len > 600) { reply(c, "413 Payload Too Large", "text/plain", "too large"); delay(20); c.stop(); return; }
  while (body.length() < len && (long)(deadline - millis()) > 0) {
    if (c.available()) body += (char)c.read(); else delay(1);
  }

  if (portal && req.startsWith("POST /wifi ")) {
    Config n;
    memset(&n, 0, sizeof n);
    n.magic = CONFIG_MAGIC;
    bool ok = formValue(body, "ssid", n.ssid, sizeof n.ssid) &&
              formValue(body, "pass", n.pass, sizeof n.pass) &&
              formValue(body, "pin", n.pin, sizeof n.pin) && n.ssid[0] && strlen(n.pin) >= 4;
    if (!ok) reply(c, "400 Bad Request", "text/plain", "入力を確認してください (PINは4〜16文字)");
    else {
      EEPROM.put(0, n);
      reply(c, "200 OK", "text/plain", "保存しました。再起動します。スマホをいつものWi-Fiに戻し、LEDに流れるIPアドレスを開いてください。");
      delay(500); c.stop(); delay(500);
      NVIC_SystemReset();
    }
  } else if (portal) {
    reply(c, "200 OK", "text/html", SETUP_PAGE);
  } else if (req.startsWith("POST /update ")) {
    char sha[41], pin[17];
    if (!formValue(body, "sha", sha, sizeof sha) || !validSha(sha)) {
      reply(c, "400 Bad Request", "text/plain", "bad sha");
    } else if (!formValue(body, "pin", pin, sizeof pin) || strcmp(pin, cfg.pin)) {
      delay(1000);
      reply(c, "403 Forbidden", "text/plain", "PINが違います");
    } else {
      reply(c, "200 OK", "text/plain", "ok");
      delay(300); c.stop();
      runUpdate(sha);
    }
  } else if (req.startsWith("GET /info ")) {
    reply(c, "200 OK", "application/json",
          (String("{\"build\":") + FW_BUILD + ",\"repo\":\"" OTA_REPO "\"}").c_str());
  } else if (req.startsWith("GET / ")) {
    reply(c, "200 OK", "text/html", MAIN_PAGE);
  } else {
    reply(c, "404 Not Found", "text/plain", "not found");
  }
  delay(20);
  c.stop();
}

bool PhoneOTAClass::connect() {
  for (int i = 0; i < 3; i++) {
    WiFi.begin(cfg.ssid, cfg.pass);
    unsigned long t = millis();
    while (millis() - t < 10000) {
      if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) return true;
      delay(250);
    }
  }
  return false;
}

void PhoneOTAClass::setupPortal(unsigned long timeoutMs) {
  Serial.println("Setup: join Wi-Fi 'R4-Setup' (pass: phoneota), open http://192.168.4.1");
  WiFi.disconnect();
  if (WiFi.beginAP(AP_NAME, AP_PASS) != WL_AP_LISTENING) { showText("AP ERR"); return; }
  delay(1000);
  server.begin();
  showText("SETUP 192.168.4.1");
  unsigned long start = millis();
  // 待っている間に誰かが接続したら、設定が終わるまで待ち続ける
  while (!timeoutMs || WiFi.status() == WL_AP_CONNECTED || millis() - start < timeoutMs) {
    serve(true);
    delay(5);
  }
  WiFi.end();
}

void PhoneOTAClass::begin() {
  Serial.begin(115200);
  if (WiFi.status() == WL_NO_MODULE) { showText("NO WIFI MODULE"); return; }
  Serial.print("Wi-Fi firmware: "); Serial.println(WiFi.firmwareVersion());

  EEPROM.get(0, cfg);
  cfg.ssid[sizeof cfg.ssid - 1] = cfg.pass[sizeof cfg.pass - 1] = cfg.pin[sizeof cfg.pin - 1] = 0;
  if (cfg.magic != CONFIG_MAGIC || strlen(cfg.pin) < 4) setupPortal(0);

  if (!connect()) {
    setupPortal(60000);   // つながらない時は1分だけ再設定を受け付け、その後オフラインで動く
    return;
  }
  _online = true;
  server.begin();
  String ip = WiFi.localIP().toString();
  Serial.print("Open http://"); Serial.println(ip);
  showText(ip.c_str());
  // 自分のプログラムが固まっていても、リセット直後のこの8秒なら更新できる
  unsigned long t = millis();
  while (millis() - t < 8000) { serve(false); delay(5); }
}

void PhoneOTAClass::poll() {
  static unsigned long last = 0;
  if (!_online || millis() - last < 200) return;   // 確認は0.2秒おき
  serve(false);
  last = millis();
}
