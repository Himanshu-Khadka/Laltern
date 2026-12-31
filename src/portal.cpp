#include "portal.h"
#include <WebServer.h>
#include <uri/UriBraces.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <SD_MMC.h>
#include <ArduinoJson.h>
#include "board.h"
#include "library.h"
#include "ask.h"
#include "mcp.h"
#include "news.h"
#include "power.h"
#include "radio.h"
#include "schedule.h"
#include "settings.h"
#include <sys/time.h>
#include "portal_page.h"

static WebServer* server = nullptr;
static DNSServer* dns = nullptr;
static bool active = false;     // the whole portal
static bool listening = false;  // only the news address
static bool newsIn = false;
static int wrongCodes = 0;
static int received = 0;
static String lastEvent;
static uint32_t lastActivity = 0;
static bool changed = false;

// The home network. Joining it, or a new one the owner just typed, takes a
// few seconds; the screen follows.
enum HomeState { HOME_OFF, HOME_JOINING, HOME_UP };
static HomeState home = HOME_OFF;
static bool ownView = false;          // the screen shows EZREAD's own network
static bool ownWanted = false;        // because the owner pressed for it
static String trySsid, tryPass;       // what is being joined
static bool asked = false;            // a new network was typed on the page
static String askSsid, askPass;
static uint32_t homeSince = 0, askedAt = 0, ownUsed = 0;
static String homeNote;               // why joining did not work
static String pass;                   // in the QR code, new each time
static PortalView view;
static const uint32_t kJoinMs = 25000;

// Upload in progress.
static fs::File upFile;
static String upTemp, upFinal, upError;
static bool upAllowed = false;

static void touch() { lastActivity = millis(); }

// Pages reached through EZREAD's own network need no code: joining it already
// took the Wi-Fi password. Through the home network they need the pass from
// the QR code, or the 4-digit code.
static bool viaOwnNetwork() { return radioOwnIp() != IPAddress() && server->client().localIP() == radioOwnIp(); }

static bool hasPass() {
  const String c = "; " + server->header("Cookie") + ";";
  const int at = c.indexOf("; ezread=");
  return at >= 0 && keyMatches(c.substring(at + 9, c.indexOf(';', at + 9)).c_str(), pass.c_str());
}

static bool allowed() {
  if (viaOwnNetwork()) { ownUsed = millis(); return true; }
  if (hasPass()) return true;
  // Four digits are quickly guessed by a program, so stop answering after a
  // few wrong ones until the portal is opened again.
  if (wrongCodes >= 20) return false;
  if (server->authenticate("ezread", settings.accessCode.c_str())) return true;
  if (server->hasHeader("Authorization")) wrongCodes++;
  return false;
}

static bool guard() {
  touch();
  if (allowed()) return true;
  server->requestAuthentication(BASIC_AUTH, EZREAD_NAME, "Enter the 4-digit code shown on the reader.");
  return false;
}

// The address in the QR code. It hands the pass to the browser and goes on to
// the page, so the pass does not stay in the address line.
static void handlePass() {
  touch();
  if (wrongCodes < 20 && !keyMatches(server->pathArg(0).c_str(), pass.c_str())) wrongCodes++;
  else if (wrongCodes < 20) server->sendHeader("Set-Cookie", "ezread=" + pass + "; Path=/; HttpOnly; SameSite=Lax");
  server->sendHeader("Cache-Control", "no-store");
  server->sendHeader("Location", "/", true);
  server->send(302, "text/plain", "");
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
  doc["name"] = EZREAD_NAME;
  doc["version"] = EZREAD_VERSION;
  doc["free"] = sdFreeBytes();
  doc["total"] = sdTotalBytes();
  doc["ssid"] = settings.homeSsid;
  doc["home"] = home == HOME_UP ? "up" : home == HOME_JOINING ? "joining" : "off";
  doc["joining"] = asked ? askSsid : trySsid;
  doc["note"] = homeNote;
  doc["own"] = viaOwnNetwork();
  doc["change"] = ownView && settings.homeSsid.length() > 0;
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
    upTemp = String(EZREAD_DIR "/upload.part");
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

static void join(const String& ssid, const String& key) {
  trySsid = ssid;
  tryPass = key;
  home = HOME_JOINING;
  homeSince = millis();
  radioJoin(ssid, key);
  changed = true;
}

static void startOwn() {
  if (radioOwnIp() == IPAddress()) {
    if (!radioOwnStart(radioOwnName(), settings.apPass)) return;
    dns = new DNSServer();
    dns->setErrorReplyCode(DNSReplyCode::NoError);
    dns->start(53, "*", radioOwnIp());
  }
  ownUsed = millis();
}

static void stopOwn() {
  if (dns) {
    dns->stop();
    delete dns;
    dns = nullptr;
  }
  radioOwnStop();
}

static void showOwn() {
  startOwn();
  ownView = true;
  changed = true;
}

// The page asks to join another network. The answer goes out first, then
// portalLoop does it; what was saved stays until the new one works.
static void handleWifi() {
  if (!guard()) return;
  String ssid = server->arg("ssid");
  ssid.trim();
  if (ssid.length() > 32) return sendError(400, "Network name is too long");
  String key = server->arg("pass");
  if (key.length() > 63) return sendError(400, "Password is too long");
  // An empty password field keeps the saved one for the same network.
  if (key.isEmpty() && ssid == settings.homeSsid) key = settings.homePass;
  asked = true;
  askedAt = millis();
  askSsid = ssid;
  askPass = key;
  homeNote = "";
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
}

static void saveHome(const String& ssid, const String& key) {
  if (ssid == settings.homeSsid && key == settings.homePass) return;
  settings.homeSsid = ssid;
  settings.homePass = key;
  settingsSave();
}

static void mindHome() {
  const uint32_t now = millis();
  if (asked && now - askedAt > 400) {
    asked = ownWanted = false;
    if (askSsid.isEmpty()) {
      saveHome("", "");
      showOwn();  // first, so the radio never goes off in between
      radioLeave();
      home = HOME_OFF;
    } else {
      join(askSsid, askPass);
    }
    return;
  }
  const bool up = home != HOME_OFF && radioHomeUp(trySsid);
  if (home == HOME_JOINING && up) {
    home = HOME_UP;
    const bool isNew = trySsid != settings.homeSsid || tryPass != settings.homePass;
    saveHome(trySsid, tryPass);
    // Stay where the owner wanted to change the network, or where a new one
    // just failed and can be tried again.
    if (isNew || (!ownWanted && homeNote.isEmpty())) {
      homeNote = "";
      ownView = false;
    }
    changed = true;
  } else if (home == HOME_JOINING && now - homeSince > kJoinMs) {
    const bool wasNew = trySsid != settings.homeSsid || tryPass != settings.homePass;
    if (wasNew || homeNote.isEmpty())
      homeNote = "Could not join " + trySsid + (wasNew ? ". Check the name and the password." : ".");
    if (wasNew && settings.homeSsid.length()) {
      join(settings.homeSsid, settings.homePass);
    } else {
      startOwn();  // first, so the radio never goes off in between
      radioLeave();
      home = HOME_OFF;
    }
    showOwn();
  } else if (home == HOME_UP && !up) {
    home = HOME_JOINING;  // the router went away; the radio looks for it by itself
    homeSince = now;
    changed = true;
  }
  // Its own network goes once nobody needs it, so phones return to the home one.
  if (!ownView && radioOwnIp() != IPAddress() && home == HOME_UP && now - homeSince > 30000 && now - ownUsed > 30000) stopOwn();
}

void portalToggle() {
  touch();
  ownWanted = !ownView;
  if (!ownView) {
    homeNote = "";
    showOwn();
  } else if (home == HOME_UP) {
    homeNote = "";
    ownView = false;
    changed = true;
  } else if (home == HOME_OFF && settings.homeSsid.length()) {
    homeNote = "";
    join(settings.homeSsid, settings.homePass);
    ownView = false;
  }
}

// ---------------------------------------------------------------- news

static bool newsGuard() {
  if (keyMatches(bearerKey(server->header("Authorization").c_str()), settings.newsKey.c_str())) return true;
  delay(200);
  server->sendHeader("WWW-Authenticate", "Bearer");
  sendError(401, "Send the news key as: Authorization: Bearer <key>");
  return false;
}

static void takeNews(Briefing& b) {
  b.at = 0;  // the reader's own clock counts
  newsAccept(b);
  newsIn = true;
  settings.newsAt = (uint32_t)time(nullptr);
  settingsSave();
  lastEvent = "Received news: " + String(b.title.c_str());
  changed = true;
}

static void handleNewsPost() {
  touch();
  if (!newsGuard()) return;
  Briefing b;
  std::string why;
  if (!briefingParse(server->arg("plain").c_str(), b, why)) return sendError(400, why.c_str());
  takeNews(b);
  JsonDocument doc;
  doc["ok"] = true;
  doc["saved"] = !newsNotSaved();
  sendJson(200, doc);
}

static void handleNewsGet() {
  if (!newsGuard()) return;
  JsonDocument doc;
  doc["ok"] = true;
  doc["name"] = EZREAD_NAME;
  doc["version"] = EZREAD_VERSION;
  doc["briefings"] = newsCount();
  sendJson(200, doc);
}

// Agents on the home network, over the Model Context Protocol.
static bool mcpNews(const std::string& json, std::string& said) {
  Briefing b;
  if (!briefingParse(json, b, said)) return false;
  takeNews(b);
  said = newsNotSaved() ? "It is on the reader, but could not be kept on the memory card." : "It is on the reader.";
  return true;
}

static std::string mcpStatus() {
  String s = EZREAD_NAME " " EZREAD_VERSION ".";
  const int battery = batteryPercent();
  if (battery >= 0) s += " Battery " + String(battery) + "%.";
  s += sdReady() ? " " + String(listBookFiles().size()) + " books on the card." : String(" No memory card.");
  Briefing b;
  if (newsGet(0, b)) s += " Newest briefing: \"" + String(b.title.c_str()) + "\"" + (clockKnown(b.at) ? ", " + String(dayText(b.at, time(nullptr)).c_str()) + " at " + clockText(b.at).c_str() : String("")) + ".";
  return s.c_str();
}

static void handleMcp() {
  touch();
  // A web page must not reach the reader through its visitor's browser.
  const String origin = server->header("Origin");
  if (origin.length() && origin != "http://" + server->header("Host")) return sendError(403, "Not from a web page");
  if (server->method() != HTTP_POST) {
    server->sendHeader("Allow", "POST");
    return sendError(405, "Use POST");
  }
  if (!newsGuard()) return;
  McpRequest q;
  q.body = server->arg("plain").c_str();
  q.version = server->header("MCP-Protocol-Version").c_str();
  q.method = server->header("Mcp-Method").c_str();
  q.name = server->header("Mcp-Name").c_str();
  const McpReply r = mcpAnswer(q, {EZREAD_VERSION, mcpNews, mcpStatus});
  server->send(r.code, "application/json", r.body.c_str());
}

static void addNewsRoutes() {
  // The Authorization header is always kept.
  const char* keys[] = {"Host", "Cookie", "Origin", "MCP-Protocol-Version", "Mcp-Method", "Mcp-Name"};
  server->collectHeaders(keys, sizeof keys / sizeof keys[0]);
  server->on("/mcp", HTTP_ANY, handleMcp);
  server->on("/api/news", HTTP_POST, handleNewsPost);
  server->on("/api/news", HTTP_GET, handleNewsGet);
}

// The page sends the phone's time and time zone, so nobody has to set them.
static void handleClock() {
  if (!guard()) return;
  const time_t now = strtoul(server->arg("now").c_str(), nullptr, 10);
  const String tz = server->arg("tz");
  if (!clockKnown(now) || !timeZoneOk(tz.c_str())) return sendError(400, "Not a time");
  struct timeval tv = {now, 0};
  settimeofday(&tv, nullptr);
  if (tz != settings.timeZone) {
    settings.timeZone = tz;
    settingsSave();
  }
  settingsApplyTimeZone();
  server->send(204);
}

// Connecting AI apps through the online inbox: a code to type in the app, the
// list of connected apps, or disconnecting them all.
static void handleInbox() {
  if (!guard()) return;
  touch();
  const String what = server->arg("do");
  if (inboxAddress().isEmpty()) return sendError(400, "No inbox is set up yet");
  if (home != HOME_UP) return sendError(409, "EZREAD needs your home Wi-Fi for this. Save it below first.");
  String why;
  std::vector<InboxApp> apps;
  InboxCode code;
  bool ok = what != "disconnect" || inboxDisconnect(why);
  ok = ok && inboxGetApps(apps, why);
  if (ok && what == "code") ok = inboxGetCode(code, why);
  if (!ok) return sendError(502, ("The inbox can't be reached: " + why).c_str());
  JsonDocument doc;
  doc["ok"] = true;
  JsonArray a = doc["apps"].to<JsonArray>();
  for (const InboxApp& x : apps) {
    JsonObject o = a.add<JsonObject>();
    o["name"] = x.name;
    o["since"] = x.since;
  }
  if (what == "code") {
    doc["code"] = code.code;
    doc["address"] = code.address;
    doc["minutes"] = code.minutes;
    lastEvent = "Code for your AI app: " + String(code.code.c_str());
    changed = true;
    if (settings.newsSource != NEWS_INBOX) {
      settings.newsSource = NEWS_INBOX;
      settingsSave();
    }
  }
  sendJson(200, doc);
}

static void sendSetup() {
  JsonDocument doc;
  doc["inbox"] = inboxAddress();
  doc["inboxUrl"] = settings.inboxUrl;
  doc["inboxPost"] = inboxAddress() + "/v1/news";
  doc["inboxSend"] = settings.inboxId + "." + settings.inboxSend;
  doc["source"] = settings.newsSource;
  doc["minute"] = settings.newsMinute;
  doc["mail"] = newsMailAddress();
  doc["box"] = newsBoxUrl();
  doc["url"] = settings.newsUrl;
  doc["urlKey"] = settings.newsUrlKey.length() > 0;
  JsonArray who = doc["services"].to<JsonArray>();
  for (int i = 0; i < ASK_COUNT; i++) {
    JsonObject o = who.add<JsonObject>();
    o["name"] = askInfo(i).name;
    o["model"] = askInfo(i).model;
  }
  doc["service"] = settings.askService;
  doc["askKey"] = settings.askKey.length() > 0;  // never the key itself
  doc["askModel"] = settings.askModel;
  doc["askWhat"] = settings.askWhat;
  doc["key"] = settings.newsKey;
  doc["listen"] = settings.newsListen;
  doc["autoUpdate"] = settings.autoUpdate;
  doc["home"] = settings.homeSsid.length() > 0;
  sendJson(200, doc);
}

static void handleSetupGet() {
  if (guard()) sendSetup();
}

static void handleSetupPost() {
  if (!guard()) return;
  const int source = server->arg("source").toInt(), minute = server->arg("minute").toInt();
  String url = server->arg("url");
  url.trim();
  if (source < NEWS_OFF || source > NEWS_INBOX || minute < 0 || minute > 1439) return sendError(400, "Not a setting");
  if (url.length() ? !newsAddressOk(url.c_str()) : source == NEWS_ADDRESS)
    return sendError(400, "The address must start with https:// (http:// only works inside your home network)");
  if (server->arg("urlKey").length() > 200) return sendError(400, "The key is too long");
  int service = settings.askService;
  String askKey = settings.askKey, askModel = settings.askModel, askWhat = settings.askWhat;
  if (server->hasArg("service")) {
    service = server->arg("service").toInt();
    if (service < 0 || service >= ASK_COUNT) return sendError(400, "Not a setting");
    if (service != settings.askService) askKey = "";  // never send a key to another service
    String k = server->arg("askKey");
    k.trim();
    if (k.length()) {
      if (!askKeyOk(k.c_str())) return sendError(400, "This does not look like an API key");
      askKey = k;
    }
    askModel = server->arg("askModel");
    askModel.trim();
    if (!askModelOk(askModel.c_str())) return sendError(400, "This does not look like the name of a model");
    askWhat = server->arg("askWhat");
    askWhat.trim();
    if (askWhat.length() > 1500) return sendError(400, "What to write about is too long");
  }
  if (source == NEWS_ASK && askKey.isEmpty()) return sendError(400, "Paste the API key first");
  String inbox = server->arg("inboxUrl");
  inbox.trim();
  while (inbox.endsWith("/")) inbox.remove(inbox.length() - 1);
  if (inbox.length() && !inboxAddressOk(inbox.c_str())) return sendError(400, "The inbox address must look like https://inbox.example.com");
  if (source == NEWS_INBOX && inbox.isEmpty() && !kInboxAddress[0]) return sendError(400, "Fill in the address of an inbox first");
  const bool renew = server->arg("renew") == "1";
  if (renew || inbox != settings.inboxUrl) {
    // Never show one inbox the keys of another. The old one forgets this reader.
    if (settings.newsSource == NEWS_INBOX && home == HOME_UP) inboxClose();
    settings.inboxUrl = inbox;
    settingsNewInbox();
  }
  settings.askService = service;
  settings.askKey = askKey;
  settings.askModel = askModel;
  settings.askWhat = askWhat;
  if (url != settings.newsUrl) {
    settings.newsUrlKey = "";  // never send a key to an address it wasn't meant for
    settings.newsPrint = 0;
  }
  settings.newsSource = source;
  settings.newsMinute = minute;
  settings.newsUrl = url;
  if (server->arg("urlKey").length()) settings.newsUrlKey = server->arg("urlKey");
  settings.newsListen = server->arg("listen") == "1";
  settings.autoUpdate = server->arg("autoUpdate") == "1";
  if (renew) {
    settingsNewMailbox();
    settingsNewKey();
    settings.newsSeen = 0;
  }
  settingsSave();
  sendSetup();
}

static void handleNotFound() {
  touch();
  // Phones check a few known addresses to find sign-in pages; send them all
  // to the portal so it opens by itself on EZREAD's network.
  if (viaOwnNetwork()) {
    server->sendHeader("Location", "http://" + radioOwnIp().toString() + "/", true);
    server->send(302, "text/plain", "");
    return;
  }
  if (!guard()) return;
  server->send(404, "text/plain", "Not found");
}

bool portalStart() {
  if (active) return true;
  listenStop();
  received = 0;
  wrongCodes = 0;
  lastEvent = homeNote = "";
  home = HOME_OFF;
  asked = ownView = ownWanted = false;
  if (settings.homeSsid.length()) {
    join(settings.homeSsid, settings.homePass);
  } else {
    showOwn();
    if (radioOwnIp() == IPAddress()) {
      radioOff();
      return false;
    }
  }
  pass = randomString("abcdefghjkmnpqrstuvwxyz23456789", 20);  // the radio is on: random enough
  server = new WebServer(80);
  server->on("/", HTTP_GET, handleRoot);
  server->on(UriBraces("/s/{}"), HTTP_GET, handlePass);
  server->on("/api/info", HTTP_GET, handleInfo);
  server->on("/upload", HTTP_POST, handleUploadDone, handleUploadChunk);
  server->on("/api/delete", HTTP_POST, handleDelete);
  server->on("/api/wifi", HTTP_POST, handleWifi);
  server->on("/api/clock", HTTP_POST, handleClock);
  server->on("/api/setup", HTTP_GET, handleSetupGet);
  server->on("/api/setup", HTTP_POST, handleSetupPost);
  server->on("/api/inbox", HTTP_POST, handleInbox);
  addNewsRoutes();
  server->onNotFound(handleNotFound);
  server->begin();
  MDNS.begin("ezread");
  MDNS.addService("http", "tcp", 80);
  active = true;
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
  stopOwn();
  radioOff();
  pass = "";
  active = false;
}

bool portalActive() { return active; }

bool listenStart() {
  if (listening) return true;
  if (active || !netIsUp()) return false;
  server = new WebServer(80);
  addNewsRoutes();
  server->onNotFound([] { sendError(404, "Only news can be sent here"); });
  server->begin();
  MDNS.begin("ezread");
  MDNS.addService("http", "tcp", 80);
  listening = true;
  Serial.println("[news] listening");
  return true;
}

void listenStop() {
  if (!listening) return;
  MDNS.end();
  server->stop();
  delete server;
  server = nullptr;
  listening = false;
  netDown();
}

bool listenActive() { return listening; }

bool portalTakeNews() {
  const bool n = newsIn;
  newsIn = false;
  return n;
}

void portalLoop() {
  if (listening) server->handleClient();
  if (!active) return;
  if (dns) dns->processNextRequest();
  server->handleClient();
  mindHome();
}

const PortalView& portalView() {
  view = PortalView();
  view.own = ownView;
  view.joining = home == HOME_JOINING;
  view.joined = home == HOME_UP;
  view.saved = settings.homeSsid.length() > 0;
  view.ssid = (home == HOME_OFF ? settings.homeSsid : trySsid).c_str();
  if (home == HOME_UP) {
    view.url = ("http://" + radioHomeIp().toString()).c_str();
    view.qr = view.url + "/s/" + pass.c_str();
  }
  view.code = settings.accessCode.c_str();
  view.ownName = radioOwnName().c_str();
  view.ownPass = settings.apPass.c_str();
  view.ownUrl = ("http://" + radioOwnIp().toString()).c_str();
  view.note = homeNote.c_str();
  view.event = lastEvent.c_str();
  view.received = received;
  return view;
}

int portalReceived() { return received; }
uint32_t portalLastActivity() { return lastActivity; }

bool portalTakeChange() {
  bool c = changed;
  changed = false;
  return c;
}
