#include "update.h"
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include "board.h"
#include "library.h"
#include "power.h"
#include "settings.h"

static const char* kStore = "ezupdate";  // apart from the settings, so versions can't disagree about it
static const uint64_t kTrialUs = 4ULL * 60 * 1000000;

static bool trial = false, justInstalled = false, undone = false;
static AfterUpdate after = AFTER_SHOW;

// The core would accept a new version the moment it starts. This makes it
// wait for updateFinishTrial().
extern "C" bool verifyRollbackLater() { return true; }

static String recall(const char* key) {
  Preferences p;
  if (!p.begin(kStore, true)) return "";
  String v = p.getString(key, "");
  p.end();
  return v;
}

static void remember(const char* key, const String& v) {
  Preferences p;
  if (!p.begin(kStore, false)) return;
  p.putString(key, v);
  p.end();
}

static void goBack(const char* why) {
  Serial.printf("[update] %s: going back to the old version\n", why);
  remember("why", why);
  Serial.flush();
  esp_ota_mark_app_invalid_rollback_and_reboot();
}

bool updateBegin() {
  esp_ota_img_states_t state;
  trial = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
  if (trial) {
    // Runs apart from the main program, so it also catches one that hangs.
    esp_timer_create_args_t t = {};
    t.callback = [](void*) { esp_ota_mark_app_invalid_rollback_and_reboot(); };
    t.name = "trial";
    esp_timer_handle_t h;
    if (esp_timer_create(&t, &h) == ESP_OK) esp_timer_start_once(h, kTrialUs);
  }
  after = (AfterUpdate)recall("after").toInt();
  const String trying = recall("trying");
  if (trying.isEmpty()) {
    after = AFTER_SHOW;
    return trial;
  }
  if (trying == EZREAD_VERSION) {
    justInstalled = true;
    if (!trial) remember("trying", "");  // a boot loader without trials: nothing left to decide
  } else {
    // The version that was installed is not the one running: it was undone.
    undone = true;
    const String why = recall("why");
    const int tries = recall("bad") == trying ? recall("tries").toInt() + 1 : 1;
    remember("bad", trying);
    remember("tries", String(tries));
    remember("trying", "");
    remember("note", "Version " + trying + " did not start properly" + (why.length() ? " (" + why + ")" : String("")) +
                         ", so EZREAD went back to " EZREAD_VERSION ".");
  }
  return trial;
}

bool updateOnTrial() { return trial; }
bool updateJustInstalled() { return justInstalled; }
bool updateUndone() { return undone; }
AfterUpdate updateAfter() { return after; }
String updateNote() { return recall("note"); }

void updateFinishTrial(bool screenOk, bool cardOk) {
  if (!trial) return;
  if (!screenOk) goBack("the screen did not start");
  if (recall("card") == "1" && !cardOk) goBack("the memory card could not be read");
  // Without Wi-Fi this version could never be replaced again.
  String why;
  Release r;
  bool newer;
  if (!updateCheck(r, newer, why, nullptr)) goBack(why.c_str());
  esp_ota_mark_app_valid_cancel_rollback();
  trial = false;
  remember("trying", "");
  remember("bad", "");
  remember("note", "Updated to version " EZREAD_VERSION ".");
  Serial.println("[update] version " EZREAD_VERSION " works and stays");
  netDown();
}

bool updateCheck(Release& r, bool& newer, String& why, StopFn stop) {
  if (!netUp(40000, why, stop)) return false;
  String body;
  if (!netGetText(releaseInfoUrl(EZREAD_REPO).c_str(), "", 4096, body, why, stop)) return false;
  const esp_partition_t* room = esp_ota_get_next_update_partition(nullptr);
  if (!room || !releaseParse(body.c_str(), room->size, r)) {
    why = "the newest version on GitHub has no file EZREAD can use";
    return false;
  }
  newer = versionCompare(r.version, EZREAD_VERSION) > 0;
  settings.updateCheckedAt = time(nullptr);
  settingsSave();
  return true;
}

UpdateState updateState() {
  UpdateState s;
  s.running = EZREAD_VERSION;
  s.tried = recall("bad").c_str();
  s.tries = recall("tries").toInt();
  s.battery = batteryPercent();
  s.usbPower = onUsbPower();
  return s;
}

void updateInstall(const Release& r, AfterUpdate then, String& why, StopFn stop, std::function<void(int)> progress) {
  if (!netUp(40000, why, stop)) return;
  Serial.printf("[update] getting %s, %u bytes\n", r.version.c_str(), (unsigned)r.size);
  bool open = false;
  int shown = -1;
  Download d;
  d.maxSize = d.exactSize = r.size;
  d.stop = stop;
  d.take = [&](const uint8_t* p, size_t n, uint32_t got) {
    if (got == n) {  // the first piece, also of a new attempt
      if (open) Update.abort();
      open = Update.begin(r.size, U_FLASH) && Update.setSHA256(r.sha256.c_str());
    }
    if (!open || Update.write((uint8_t*)p, n) != n) return false;
    const int percent = (uint64_t)got * 100 / r.size;
    if (progress && percent / 10 != shown / 10) progress(shown = percent);
    return true;
  };
  if (!netGet(releaseAppUrl(EZREAD_REPO, r).c_str(), d, why)) {
    if (open) Update.abort();
    return;
  }
  // Noted first, so a new version can never start without being on trial.
  remember("trying", r.version.c_str());
  remember("after", String((int)then));
  remember("card", sdReady() ? "1" : "0");
  remember("why", "");
  if (!Update.end()) {  // compares the fingerprint, then makes it start next
    Serial.printf("[update] refused: %s\n", Update.errorString());
    remember("trying", "");
    why = "the download was damaged, so it was not installed";
    return;
  }
  netDown();
  Serial.println("[update] installed, starting it");
  Serial.flush();
  ESP.restart();
}
