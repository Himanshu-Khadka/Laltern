#include "net.h"
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <esp_netif.h>
#include <sys/time.h>
#include <memory>
#include "board.h"
#include "chunked.h"
#include "schedule.h"
#include "settings.h"

// The certificate authorities that come with the ESP32 core.
extern const uint8_t caStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t caEnd[] asm("_binary_x509_crt_bundle_end");

bool netIsUp() { return WiFi.status() == WL_CONNECTED; }

int netBars() {
  if (!netIsUp()) return 0;
  const int rssi = WiFi.RSSI();
  return rssi > -65 ? 3 : rssi > -78 ? 2 : 1;
}

void netDown() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

static bool join(uint32_t waitMs, String& why, StopFn stop) {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("ezread");
  WiFi.begin(settings.homeSsid.c_str(), settings.homePass.length() ? settings.homePass.c_str() : nullptr);
  const uint32_t t0 = millis();
  while (!netIsUp()) {
    if (stop && stop()) { why = "stopped"; return false; }
    if (millis() - t0 > waitMs) {
      why = WiFi.status() == WL_NO_SSID_AVAIL ? "the network \"" + settings.homeSsid + "\" is not in reach"
                                             : "EZREAD could not join \"" + settings.homeSsid + "\"";
      return false;
    }
    delay(50);
  }
  return true;
}

// The router names the server that turns names like github.com into
// addresses. Some name one that doesn't answer, or none. Public servers fill
// the places the router leaves empty and are asked when its own is silent.
static void backUpNames() {
  static const IPAddress kPublic[3] = {IPAddress(1, 1, 1, 1), IPAddress(1, 1, 1, 1), IPAddress(8, 8, 8, 8)};
  esp_netif_t* net = esp_netif_get_default_netif();
  for (int i = 0; net && i < 3; i++) {
    esp_netif_dns_info_t d = {};
    if (esp_netif_get_dns_info(net, (esp_netif_dns_type_t)i, &d) != ESP_OK) continue;
    if (d.ip.type != ESP_IPADDR_TYPE_V4 || d.ip.u_addr.ip4.addr) continue;
    d.ip.u_addr.ip4.addr = (uint32_t)kPublic[i];
    esp_netif_set_dns_info(net, (esp_netif_dns_type_t)i, &d);
  }
}

bool netUp(uint32_t waitMs, String& why, StopFn stop) {
  if (netIsUp()) return true;
  if (settings.homeSsid.isEmpty()) { why = "no home Wi-Fi is saved"; return false; }
  if (!join(waitMs, why, stop)) {
    netDown();
    return false;
  }
  backUpNames();
  return true;
}

static void setClock(const String& date) {
  const time_t t = parseHttpDate(date.c_str());
  if (!t) return;
  struct timeval tv = {t, 500000};
  settimeofday(&tv, nullptr);
}

static bool getOnce(const String& url, Download& d, String& why, bool& again) {
  again = false;
  const bool secure = url.startsWith("https://");
  const int from = secure ? 8 : 7;
  int to = from;
  while (to < (int)url.length() && !strchr(":/?#", url[to])) to++;
  const String host = url.substring(from, to);
  IPAddress ip;
  if (Network.hostByName(host.c_str(), ip) != 1) {
    why = "the name " + host + " could not be found";
    again = true;
    return false;
  }
  // On the heap: together they are too big for a comfortable stack.
  std::unique_ptr<NetworkClient> client;
  if (secure) {
    auto* c = new NetworkClientSecure();
    c->setCACertBundle(caStart, caEnd - caStart);
    c->setHandshakeTimeout(20);
    client.reset(c);
  } else {
    client.reset(new NetworkClient());
  }
  HTTPClient http;
  // Version 1.0 gives a plain stream of bytes. Some services only answer 1.1.
  const bool posting = d.post.length() > 0;
  http.useHTTP10(!posting);
  http.setReuse(false);
  http.setUserAgent(EZREAD_NAME "/" EZREAD_VERSION);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);  // GitHub hands downloads to another server
  http.setRedirectLimit(5);
  http.setConnectTimeout(10000);
  http.setTimeout(posting ? 60000 : 10000);
  if (!http.begin(*client, url)) { why = "the address is not valid"; return false; }
  if (d.key.length()) http.addHeader("Authorization", "Bearer " + d.key);
  for (const auto& h : d.headers) http.addHeader(h.first, h.second);
  const char* keep[] = {"Date", "Transfer-Encoding"};
  http.collectHeaders(keep, 2);
  const int code = posting ? http.sendRequest("POST", (uint8_t*)d.post.c_str(), d.post.length()) : http.GET();
  if (posting && code != HTTPC_ERROR_CONNECTION_REFUSED) d.sent = true;
  d.code = code > 0 ? code : 0;
  if (secure && code > 0) setClock(http.header("Date"));
  if (code != 200) {
    if (code > 0) {
      why = host + " answered " + String(code);
      again = code >= 500;
      if (posting && http.getSize() < 16 * 1024) d.error = http.getString().substring(0, 4096);
    } else {
      char detail[80] = "";
      const int err = secure ? ((NetworkClientSecure*)client.get())->lastError(detail, sizeof detail) : 0;
      Serial.printf("[net] %s: %d, tls -0x%04X %s, %u bytes free\n", host.c_str(), code, (unsigned)-err, detail, (unsigned)ESP.getFreeHeap());
      why = err < -1 ? "the secure connection to " + host + " failed" : host + " did not answer";
      again = true;
    }
    http.end();
    return false;
  }
  const int size = http.getSize();
  if ((d.exactSize && size >= 0 && size != (int)d.exactSize) || (size > 0 && (uint32_t)size > d.maxSize)) {
    why = "the download has the wrong size";
    http.end();
    return false;
  }
  const bool chunked = http.header("Transfer-Encoding").equalsIgnoreCase("chunked");
  Unchunk chunks;
  NetworkClient* in = http.getStreamPtr();
  std::unique_ptr<uint8_t[]> buf(new uint8_t[4096]);
  uint32_t got = 0, moved = millis();
  const uint32_t began = moved;
  bool ok = true;
  while (size < 0 || got < (uint32_t)size) {
    if (d.stop && d.stop()) { why = "stopped"; ok = false; break; }
    if (d.totalMs && millis() - began > d.totalMs) { why = host + " did not finish in time"; ok = false; break; }
    int n = in->available();
    if (n > 0) {
      n = in->read(buf.get(), n > 4096 ? 4096 : n);
      if (n <= 0) continue;
      moved = millis();
      if (chunked) n = chunks.feed(buf.get(), n);
      got += n;
      if (got > d.maxSize) { why = "the answer is too long"; ok = false; break; }
      if (n && !d.take(buf.get(), n, got)) {
        if (d.enough) break;
        why = "it could not be saved";
        ok = false;
        break;
      }
      if (chunks.done || chunks.broken) break;
    } else if (!in->connected()) {
      break;
    } else if (millis() - moved > d.idleMs) {
      why = "the connection broke off";
      again = true;
      ok = false;
      break;
    } else {
      delay(2);
    }
  }
  http.end();
  if (!ok) return false;
  if (d.enough) return true;
  if ((chunked && !chunks.done) || (size > 0 && got != (uint32_t)size) || (d.exactSize && got != d.exactSize)) {
    why = "the connection broke off";
    again = got == 0;
    return false;
  }
  return true;
}

bool netGet(const String& url, Download& d, String& why) {
  for (int attempt = 0; ; attempt++) {
    bool again;
    if (getOnce(url, d, why, again)) return true;
    Serial.printf("[net] %s\n", why.c_str());
    if (!again || d.sent || attempt == 2 || (d.stop && d.stop())) return false;
    delay(1500);
  }
}

bool netGetText(const String& url, const String& key, uint32_t maxSize, String& out, String& why, StopFn stop) {
  Download d;
  d.maxSize = maxSize;
  d.key = key;
  d.stop = stop;
  d.take = [&](const uint8_t* p, size_t n, uint32_t got) {
    if (got == n) out = "";  // a new attempt starts over
    return out.concat((const char*)p, n);
  };
  out = "";
  return netGet(url, d, why);
}

bool netGetTime(const String& url) {
  String out, why;
  netGetText(url, "", 64 * 1024, out, why);
  return clockKnown(time(nullptr));
}
