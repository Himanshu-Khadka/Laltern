#include "portal.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <SD_MMC.h>
#include <ArduinoJson.h>
#include "board.h"
#include "library.h"
#include "settings.h"
#include "portal_page.h"

static WebServer* server = nullptr;
static DNSServer* dns = nullptr;
static bool active = false;
static String apName;
static int received = 0;
static String lastEvent;
static uint32_t lastActivity = 0;
static bool changed = false;
static bool homeWasUp = false;

// Upload in progress.
static fs::File upFile;
static String upTemp, upFinal, upError;
static bool upAllowed = false;

static void touch() { lastActivity = millis(); }

// Pages reached through Laltern's own network need no code: joining it already
// took the Wi-Fi password. Through the home network they need the code.
static bool viaOwnNetwork() { return server->client().localIP() == WiFi.softAPIP(); }

static bool allowed() {
  if (viaOwnNetwork()) return true;
  return server->authenticate("laltern", settings.accessCode.c_str());
}

static bool guard() {
  touch();
  if (allowed()) return true;
  server->requestAuthentication(BASIC_AUTH, LALTERN_NAME, "Enter the 4-digit code shown on the reader.");
  return false;
}

static void sendJson(int code, JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  server->sendHeader("Cache-Control", "no-store");
  server->send(code, "application/json", out);
}

static void sendError(int code, const char* msg) {
  JsonDocument doc;
  doc["ok"] = false;
  doc["error"] = msg;
  sendJson(code, doc);
}

static void handleRoot() {
  if (!guard()) return;
  server->sendHeader("Cache-Control", "no-store");
  server->send_P(200, "text/html; charset=utf-8", kPortalPage);
}

static void handleInfo() {
  if (!guard()) return;
  JsonDocument doc;
  doc["name"] = LALTERN_NAME;
  doc["version"] = LALTERN_VERSION;
  doc["free"] = sdFreeBytes();
  doc["total"] = sdTotalBytes();
  doc["ssid"] = settings.homeSsid;
  doc["home"] = portalHomeStatus();
  JsonArray arr = doc["books"].to<JsonArray>();
  for (const BookFile& b : listBookFiles()) {
    JsonObject o = arr.add<JsonObject>();
    o["name"] = b.name;
    o["path"] = b.path;
    o["size"] = b.size;
  }
  sendJson(200, doc);
}

// Keeps a file name safe for the card: no folders or odd characters.
static String cleanName(String n) {
  int slash = max(n.lastIndexOf('/'), n.lastIndexOf('\\'));
  if (slash >= 0) n = n.substring(slash + 1);
  String out;
  for (size_t i = 0; i < n.length(); i++) {
    char c = n[i];
    if ((uint8_t)c < 0x20 || strchr("\\/:*?\"<>|", c)) c = '_';
    out += c;
  }
  out.trim();
  while (out.startsWith(".")) out.remove(0, 1);
  if (out.length() > 120) {
    int dot = out.lastIndexOf('.');
    String ext = dot > 0 ? out.substring(dot) : "";
    out = out.substring(0, 120 - ext.length()) + ext;
  }
  return out;
}

static String uniquePath(const String& name) {
  String path = String(BOOKS_DIR "/") + name;
  if (!SD_MMC.exists(path)) return path;
  int dot = name.lastIndexOf('.');
  String base = name.substring(0, dot), ext = name.substring(dot);
  for (int i = 2; i < 1000; i++) {
    path = String(BOOKS_DIR "/") + base + " (" + i + ")" + ext;
    if (!SD_MMC.exists(path)) return path;
  }
  return "";
}

static void handleUploadChunk() {
  HTTPUpload& up = server->upload();
  touch();
  if (up.status == UPLOAD_FILE_START) {
    upError = "";
    upFinal = "";
    upAllowed = allowed();
    if (!upAllowed) return;
    String name = cleanName(up.filename);
    String lower = name;
    lower.toLowerCase();
    if (!lower.endsWith(".epub") && !lower.endsWith(".txt")) {
      upError = "Only EPUB and TXT books";
      return;
    }
    if (!sdReady()) {
      upError = "No memory card in the reader";
      return;
    }
    upFinal = uniquePath(name);
    if (upFinal.isEmpty()) {
      upError = "Too many books with this name";
      return;
    }
    upTemp = String(LALTERN_DIR "/upload.part");
    SD_MMC.remove(upTemp);
    upFile = SD_MMC.open(upTemp, FILE_WRITE);
    if (!upFile) upError = "Could not write to the card";
    lastEvent = "Receiving " + name;
    changed = true;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (upFile && upError.isEmpty()) {
      if (upFile.write(up.buf, up.currentSize) != up.currentSize) {
        upError = "The card is full or could not be written";
        upFile.close();
        SD_MMC.remove(upTemp);
      }
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (upFile) {
      upFile.close();
      if (upError.isEmpty() && SD_MMC.rename(upTemp, upFinal)) {
        received++;
        lastEvent = "Received " + upFinal.substring(upFinal.lastIndexOf('/') + 1);
      } else {
        if (upError.isEmpty()) upError = "Could not save the book";
        SD_MMC.remove(upTemp);
      }
      changed = true;
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (upFile) upFile.close();
    SD_MMC.remove(upTemp);
    upError = "The upload stopped";
    lastEvent = "An upload stopped before it finished";
    changed = true;
  }
}

static void handleUploadDone() {
  touch();
  if (!upAllowed) {
    guard();
    return;
  }
  if (!upError.isEmpty()) return sendError(400, upError.c_str());
  if (upFinal.isEmpty()) return sendError(400, "No file received");
  JsonDocument doc;
  doc["ok"] = true;
  doc["name"] = upFinal.substring(upFinal.lastIndexOf('/') + 1);
  sendJson(200, doc);
}

static void handleDelete() {
  if (!guard()) return;
  String path = server->arg("path");
  if (path.isEmpty() || !bookDelete(path)) return sendError(404, "Book not found");
  lastEvent = "Deleted " + path.substring(path.lastIndexOf('/') + 1);
  changed = true;
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
}

static void joinHome() {
  if (settings.homeSsid.isEmpty()) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(settings.homeSsid.c_str(), settings.homePass.c_str());
}

static void handleWifi() {
  if (!guard()) return;
  String ssid = server->arg("ssid");
  ssid.trim();
  if (ssid.length() > 32) return sendError(400, "Network name is too long");
  String pass = server->arg("pass");
  if (pass.length() > 63) return sendError(400, "Password is too long");
  // An empty password field keeps the saved one for the same network.
  if (pass.isEmpty() && ssid == settings.homeSsid) pass = settings.homePass;
  settings.homeSsid = ssid;
  settings.homePass = pass;
  settingsSave();
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
  delay(50);
  WiFi.disconnect(false);
  homeWasUp = false;
  if (ssid.isEmpty()) WiFi.mode(WIFI_AP);
  else joinHome();
  changed = true;
}

static void handleNotFound() {
  touch();
  // Phones check a few known addresses to find sign-in pages; send them all
  // to the portal so it opens by itself on Laltern's network.
  if (viaOwnNetwork()) {
    server->sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server->send(302, "text/plain", "");
    return;
  }
  if (!guard()) return;
  server->send(404, "text/plain", "Not found");
}

bool portalStart() {
  if (active) return true;
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char name[20];
  snprintf(name, sizeof name, "%s-%02X%02X", LALTERN_NAME, mac[4], mac[5]);
  apName = name;
  WiFi.persistent(false);
  WiFi.mode(settings.homeSsid.isEmpty() ? WIFI_AP : WIFI_AP_STA);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  if (!WiFi.softAP(apName.c_str(), settings.apPass.c_str(), 6, 0, 4)) {
    WiFi.mode(WIFI_OFF);
    return false;
  }
  joinHome();
  dns = new DNSServer();
  dns->setErrorReplyCode(DNSReplyCode::NoError);
  dns->start(53, "*", WiFi.softAPIP());
  server = new WebServer(80);
  const char* keys[] = {"Host"};
  server->collectHeaders(keys, 1);
  server->on("/", HTTP_GET, handleRoot);
  server->on("/api/info", HTTP_GET, handleInfo);
  server->on("/upload", HTTP_POST, handleUploadDone, handleUploadChunk);
  server->on("/api/delete", HTTP_POST, handleDelete);
  server->on("/api/wifi", HTTP_POST, handleWifi);
  server->onNotFound(handleNotFound);
  server->begin();
  MDNS.begin("laltern");
  MDNS.addService("http", "tcp", 80);
  active = true;
  received = 0;
  lastEvent = "";
  homeWasUp = false;
  touch();
  changed = true;
  return true;
}

void portalStop() {
  if (!active) return;
  if (upFile) upFile.close();
  MDNS.end();
  server->stop();
  delete server;
  server = nullptr;
  dns->stop();
  delete dns;
  dns = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  active = false;
}

bool portalActive() { return active; }

void portalLoop() {
  if (!active) return;
  dns->processNextRequest();
  server->handleClient();
  bool up = WiFi.status() == WL_CONNECTED;
  if (up != homeWasUp) {
    homeWasUp = up;
    changed = true;
  }
}

String portalApName() { return apName; }
String portalApPassword() { return settings.apPass; }
String portalApUrl() { return "http://" + WiFi.softAPIP().toString(); }

String portalHomeUrl() {
  if (!active || WiFi.status() != WL_CONNECTED) return "";
  return "http://" + WiFi.localIP().toString();
}

String portalHomeStatus() {
  if (settings.homeSsid.isEmpty()) return "";
  if (WiFi.status() == WL_CONNECTED) return "Joined " + settings.homeSsid + " at " + WiFi.localIP().toString();
  return "Joining " + settings.homeSsid + "…";
}

int portalReceived() { return received; }
String portalLastEvent() { return lastEvent; }
uint32_t portalLastActivity() { return lastActivity; }

bool portalTakeChange() {
  bool c = changed;
  changed = false;
  return c;
}
