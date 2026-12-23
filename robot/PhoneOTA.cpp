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
static const uint32_t CONFIG_MAGIC = 0x52344F55;
static const uint32_t OLD_MAGIC = 0x52344F54;
static const int SETUP_PIN = A5;   // Wi-Fiにつながらず、かつA5とGNDをつないで起動した時だけ再設定

struct Net { char ssid[33]; char pass[64]; };
struct Config { uint32_t magic; Net net[2]; char pin[17]; };          // Wi-Fiは2つまで
struct OldConfig { uint32_t magic; char ssid[33]; char pass[64]; char pin[17]; };
static Config cfg;
static int cur = 0;                // 今使っている(試している) Wi-Fi

static void loadConfig() {
  EEPROM.get(0, cfg);
  if (cfg.magic == OLD_MAGIC) {     // 前の版の設定を引き継ぐ
    OldConfig o;
    EEPROM.get(0, o);
    memset(&cfg, 0, sizeof cfg);
    cfg.magic = CONFIG_MAGIC;
    memcpy(cfg.net[0].ssid, o.ssid, sizeof o.ssid);
    memcpy(cfg.net[0].pass, o.pass, sizeof o.pass);
    memcpy(cfg.pin, o.pin, sizeof o.pin);
  } else if (cfg.magic != CONFIG_MAGIC) {
    memset(&cfg, 0, sizeof cfg);
  }
  for (Net &n : cfg.net) n.ssid[32] = n.pass[63] = 0;
  cfg.pin[16] = 0;
}
static WiFiServer server(80);

static ArduinoLEDMatrix matrix;

static void startDraw() {
  static bool ready = false;
  if (!ready) ready = matrix.begin();
  matrix.beginDraw();
}

static void showText(const char *s) {
  startDraw();
  matrix.stroke(0xFFFFFFFF);
  matrix.textScrollSpeed(130);
  matrix.textFont(Font_5x7);
  matrix.beginText(0, 1, 0xFFFFFF);
  matrix.print("  ");
  matrix.print(s);
  matrix.print("  ");
  matrix.endText(SCROLL_LEFT);
  matrix.endDraw();
}

// 3桁までの数字を流さずに表示したままにする
static void showStill(const char *s) {
  startDraw();
  matrix.clear();
  matrix.stroke(0xFFFFFFFF);
  matrix.textFont(Font_4x6);
  matrix.beginText(0, 1, 0xFFFFFF);
  matrix.print(s);
  matrix.endText();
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
// OTAUpdate::startDownload() は命令が127文字までで、長いURLだと途中で切れて返事が来ない。分けて送る
static int startDownload(const char *url) {
  std::string res;
  modem.timeout(60000);
  modem.write_nowait(std::string(PROMPT(_OTA_DOWNLOAD_START)), res, "%s", CMD_WRITE(_OTA_DOWNLOAD_START));
  modem.write_nowait(std::string(PROMPT(_OTA_DOWNLOAD_START)), res, "%s", url);
  bool ok = modem.write(std::string(PROMPT(_OTA_DOWNLOAD_START)), res, ",%s\r\n", OTA_PATH);
  modem.timeout(MODEM_TIMEOUT);
  return ok ? atoi(res.c_str()) : (int)OTAUpdate::Error::Modem;
}
// 最後に書き込んだビルド
struct LastBuild { char sha[40]; uint8_t skip; };
static const int LAST_BUILD_ADDR = 256;

static void saveLastBuild(const char *sha, uint8_t skip) {
  LastBuild b;
  memset(&b, 0, sizeof b);
  memcpy(b.sha, sha, strlen(sha));
  b.skip = skip;
  EEPROM.put(LAST_BUILD_ADDR, b);
}

static void rebootAfterFailure(OTAUpdate &ota, const char *step, int code) {
  saveLastBuild("", 1);               // 次にRESETを押した時は、もう一度書き込みを試す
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
  // 書き込み中にモーターなどが動き続けないよう、全部のピンをリセット直後と同じ状態にする
  for (int p = 0; p <= A5; p++) pinMode(p, INPUT);
  showStill("UP");

  int r = ota.begin(OTA_PATH);
  if (r != OTAUpdate::OTA_ERROR_NONE) rebootAfterFailure(ota, "begin", r);
  r = ota.setCACert(root_ca);
  if (r != OTAUpdate::OTA_ERROR_NONE) rebootAfterFailure(ota, "cert", r);
  int size = startDownload(url.c_str());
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
  saveLastBuild(sha, 0);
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

// GitHub の firmware ブランチにある最新ビルドの番号(sha)を聞く
static bool latestBuild(char sha[41]) {
  WiFiSSLClient gh;
  sha[0] = 0;
  if (!gh.connect("github.com", 443)) return false;
  gh.print("GET /" OTA_REPO "/info/refs?service=git-upload-pack HTTP/1.1\r\n"
           "Host: github.com\r\nUser-Agent: r4-phone-ota\r\nConnection: close\r\n\r\n");
  String line;
  unsigned long deadline = millis() + 10000;
  while (!sha[0] && readLine(gh, line, deadline)) {
    int i = line.indexOf(" refs/heads/firmware");
    if (i >= 40) line.substring(i - 40, i).toCharArray(sha, 41);
  }
  gh.stop();
  return validSha(sha);
}

// 失敗の後は続けて2回リセットがかかるので、起動して8秒ほどたってから印を消す
static void clearSkip() {
  LastBuild b;
  EEPROM.get(LAST_BUILD_ADDR, b);
  if (b.skip != 1) return;
  b.skip = 0;
  EEPROM.put(LAST_BUILD_ADDR, b);
}

// 起動した時(RESETを押した時)に、まだ書き込んでいないビルドがあれば書き込む
static void updateOnBoot() {
  LastBuild b;
  EEPROM.get(LAST_BUILD_ADDR, b);
  if (b.skip == 1) return;            // 失敗して再起動した時は、繰り返さずに前のプログラムを動かす
  showStill("GET");
  char sha[41];
  if (!latestBuild(sha)) { showText("ERR github"); return; }
  if (memcmp(b.sha, sha, 40)) runUpdate(sha);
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

  if (req.startsWith("POST /wifi ")) {
    Net n;
    char pin[17];
    memset(&n, 0, sizeof n);
    bool ok = formValue(body, "ssid", n.ssid, sizeof n.ssid) && n.ssid[0] &&
              formValue(body, "pass", n.pass, sizeof n.pass) &&
              formValue(body, "pin", pin, sizeof pin) && strlen(pin) >= 4;
    if (!ok) reply(c, "400 Bad Request", "text/plain", "入力を確認してください (PINは4〜16文字)");
    else if (!portal && strcmp(pin, cfg.pin)) { delay(1000); reply(c, "403 Forbidden", "text/plain", "PINが違います"); }
    else {
      // 同じ名前なら上書き、空きがあれば追加、なければ今使っていない方を入れ替える
      int slot = !cfg.net[0].ssid[0] || !strcmp(cfg.net[0].ssid, n.ssid) ? 0
               : !cfg.net[1].ssid[0] || !strcmp(cfg.net[1].ssid, n.ssid) ? 1 : (portal ? 1 : 1 - cur);
      cfg.magic = CONFIG_MAGIC;
      cfg.net[slot] = n;
      strcpy(cfg.pin, pin);
      EEPROM.put(0, cfg);
      reply(c, "200 OK", "text/plain", "保存しました。再起動します。");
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
  } else if (req.startsWith("GET /setup ")) {
    reply(c, "200 OK", "text/html", SETUP_PAGE);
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

// WiFi.config() は親機モードまで有効にし、localIP() が 0.0.0.0 になるので、子機のアドレスだけを設定する
static void setStationIP(const char *ip, const char *gw, const char *mask) {
  std::string res;
  modem.begin();
  modem.write(std::string(PROMPT(_SETIP)), res, "%s%s,%s,%s,%s\r\n", CMD_WRITE(_SETIP), ip, gw, mask, gw);
}

// iPhoneのテザリングなら、アドレスをいつも 172.20.10.10 にする
static void fixTetherAddress() {
  IPAddress ip = WiFi.localIP();
  if (ip[0] != 172 || ip[1] != 20 || ip[2] != 10 || ip[3] == 10) return;
  setStationIP("172.20.10.10", "172.20.10.1", "255.255.255.240");
  delay(500);
}

// 接続を始めるだけで、つながるのは待たない
static void startJoin(int i) {
  cur = i;
  // 前の固定アドレスが残っていると他のWi-Fiで使えないので、自動取得に戻す
  WiFi.disconnect();
  setStationIP("0.0.0.0", "0.0.0.0", "0.0.0.0");
  WiFi.setTimeout(0);
  WiFi.begin(cfg.net[i].ssid, cfg.net[i].pass[0] ? cfg.net[i].pass : nullptr);
}

static int nextNet() { return cfg.net[1 - cur].ssid[0] ? 1 - cur : cur; }

// つながっていれば受付を始める
bool PhoneOTAClass::joined() {
  if (WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) return false;
  fixTetherAddress();
  server.begin();
  return _online = true;
}

bool PhoneOTAClass::connect() {
  for (int i = 0; i < 2; i++) {
    if (!cfg.net[i].ssid[0]) continue;
    startJoin(i);
    unsigned long t = millis();
    while (millis() - t < 8000) {
      if (joined()) return true;
      delay(250);
    }
  }
  return false;
}

void PhoneOTAClass::setupPortal() {
  Serial.println("Setup: join Wi-Fi 'R4-Setup' (pass: phoneota), open http://192.168.4.1");
  WiFi.disconnect();
  if (WiFi.beginAP(AP_NAME, AP_PASS) != WL_AP_LISTENING) { showText("AP ERR"); return; }
  delay(1000);
  server.begin();
  showText("SETUP 192.168.4.1");
  while (true) { serve(true); delay(5); }   // 保存されると再起動する
}

void PhoneOTAClass::begin() {
  Serial.begin(115200);
  if (WiFi.status() == WL_NO_MODULE) { showText("NO WIFI MODULE"); return; }
  Serial.print("Wi-Fi firmware: "); Serial.println(WiFi.firmwareVersion());
  Serial.print("Build: "); Serial.println(FW_BUILD);

  loadConfig();
  if (!cfg.net[0].ssid[0] || strlen(cfg.pin) < 4) setupPortal();

  if (!connect()) {
    clearSkip();
    pinMode(SETUP_PIN, INPUT_PULLUP);
    delay(5);
    bool wantSetup = digitalRead(SETUP_PIN) == LOW;
    pinMode(SETUP_PIN, INPUT);
    if (wantSetup) setupPortal();
    return;             // 自分のプログラムを動かしながら、poll() が裏で接続を試し続ける
  }
  updateOnBoot();
  IPAddress addr = WiFi.localIP();
  String ip = addr.toString();
  Serial.print("Open http://"); Serial.println(ip);
  bool tether = addr[0] == 172 && addr[1] == 20 && addr[2] == 10 && addr[3] == 10;
  if (!tether) showText(ip.c_str());   // テザリングはいつも同じアドレスなので流さない
  showStill(ip.substring(ip.lastIndexOf('.') + 1).c_str());
  // 自分のプログラムが固まっていても、リセット直後のこの8秒なら更新できる
  unsigned long t = millis();
  while (millis() - t < 8000) { serve(false); delay(5); }
  clearSkip();
}

void PhoneOTAClass::poll() {
  static unsigned long last = 0, checked = 0, tried = 0;
  if (!cfg.net[0].ssid[0] || millis() - last < 200) return;   // 確認は0.2秒おき
  if (_online) {
    if (millis() - checked > 5000) {
      checked = millis();
      if (WiFi.status() != WL_CONNECTED) { _online = false; tried = millis(); }
    }
    if (_online) serve(false);
  } else if (millis() - checked > 1000) {
    checked = millis();
    if (!joined() && millis() - tried > 12000) {   // 12秒ごとに、登録したWi-Fiを順番に試す
      startJoin(nextNet());
      tried = millis();
    }
  }
  last = millis();
}
