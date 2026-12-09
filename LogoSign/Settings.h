#pragma once
// Everything that can be changed while the sign runs, from the web page or here.
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stddef.h>

enum LogoMode : uint8_t
{
  MODE_SPIN = 0,   // turns all the way around
  MODE_FILL = 1,   // as large as fits, facing forward with some left/right swing
  MODE_BOUNCE = 2  // smaller, bouncing off the edges, facing forward with some swing
};

enum PowerAction : uint8_t
{
  POWER_NONE,
  POWER_REBOOT,
  POWER_SHUTDOWN
};

enum MessagePos : uint8_t
{
  MSG_TOP = 0,
  MSG_CENTER = 1,
  MSG_BOTTOM = 2
};

// number of fonts in MessageFonts.h
const int MESSAGE_FONTS = 4;

struct Settings
{
  uint8_t version;
  uint8_t mode;
  // what is visible
  uint8_t showTopBar;
  uint8_t showDebug;
  uint8_t showGraph;
  uint8_t showGrid;
  uint8_t showBrackets;
  uint8_t showMessage;
  // look and motion
  uint8_t background;     // 0 (black) .. 54 (white)
  uint8_t logoBrightness; // 0 .. 54
  uint8_t speed;          // percent
  uint8_t swing;          // degrees left/right in fill and bounce mode
  uint8_t bounceSize;     // percent of the fill size
  uint8_t marginX;        // pixels kept clear at the left/right edge (TVs crop the picture)
  uint8_t marginY;        // pixels kept clear at the top/bottom edge
  char title[24];         // top bar text
  char message[40];       // v1 message, kept so saved v1 settings load; unused
  // added in version 2
  uint8_t clockMode;      // top bar clock: 0 off, 1 12-hour, 2 24-hour
  uint8_t showUptime;     // top bar T+ run time
  uint8_t msgPos;         // message: 0 top, 1 center, 2 bottom
  uint8_t msgFont;        // index into messageFonts
  uint8_t msgSize;        // 1..4 times the font size
  uint8_t msgWrap;        // break long messages into lines
  uint8_t msgCaps;        // show the message in capitals
  char timezone[48];      // POSIX TZ string, e.g. EST5EDT,M3.2.0,M11.1.0
  char msg[128];          // the message

  static const uint8_t VERSION = 2;

  void setDefaults()
  {
    memset(this, 0, sizeof(*this));
    version = VERSION;
    mode = MODE_FILL;
    showTopBar = 1;
    showDebug = 1;
    showGraph = 1;
    showGrid = 1;
    showBrackets = 1;
    showMessage = 0;
    background = 0;
    logoBrightness = 54;
    speed = 100;
    swing = 25;
    bounceSize = 45;
    marginX = 12;
    marginY = 4;
    strcpy(title, "LOGOSIGN // SYS ONLINE");
    clockMode = 1;
    showUptime = 1;
    msgPos = MSG_BOTTOM;
    msgFont = 2;
    msgSize = 1;
    msgWrap = 1;
    msgCaps = 0;
    strcpy(timezone, "EST5EDT,M3.2.0,M11.1.0");
    strcpy(msg, "Welcome");
  }

  // keeps values in range after loading or a web change
  void clamp()
  {
    if (mode > MODE_BOUNCE) mode = MODE_FILL;
    if (background > 54) background = 54;
    if (logoBrightness > 54) logoBrightness = 54;
    if (speed < 10) speed = 10;
    if (speed > 250) speed = 250;
    if (swing > 60) swing = 60;
    if (bounceSize < 15) bounceSize = 15;
    if (bounceSize > 90) bounceSize = 90;
    if (marginX > 60) marginX = 60;
    if (marginY > 40) marginY = 40;
    if (clockMode > 2) clockMode = 0;
    if (msgPos > MSG_BOTTOM) msgPos = MSG_BOTTOM;
    if (msgFont >= MESSAGE_FONTS) msgFont = 0;
    if (msgSize < 1) msgSize = 1;
    if (msgSize > 4) msgSize = 4;
    title[sizeof(title) - 1] = 0;
    message[sizeof(message) - 1] = 0;
    timezone[sizeof(timezone) - 1] = 0;
    msg[sizeof(msg) - 1] = 0;
  }
};

#ifdef ARDUINO
#include <Preferences.h>

// Saving writes flash, which pauses interrupts for a moment: expect one frame
// of picture glitch on the TV when you press Save.
inline void loadSettings(Settings &s)
{
  s.setDefaults();
  Preferences p;
  if (p.begin("logosign", true))
  {
    Settings stored;
    size_t n = p.isKey("settings") ? p.getBytesLength("settings") : 0;
    if (n == sizeof(stored) && p.getBytes("settings", &stored, n) == n && stored.version == Settings::VERSION)
      s = stored;
    else if (n == offsetof(Settings, clockMode) && p.getBytes("settings", &s, n) == n && s.version == 1)
    {
      // version 1 had everything up to the old message: keep it, new fields get defaults
      Settings d;
      d.setDefaults();
      memcpy((char *)&s + n, (const char *)&d + n, sizeof(s) - n);
      snprintf(s.msg, sizeof(s.msg), "%s", s.message);
      s.version = Settings::VERSION;
    }
    else
      s.setDefaults();
    p.end();
  }
  s.clamp();
}

inline bool saveSettings(const Settings &s)
{
  Preferences p;
  if (!p.begin("logosign", false)) return false;
  bool ok = p.putBytes("settings", &s, sizeof(s)) == sizeof(s);
  p.end();
  return ok;
}
#else
inline void loadSettings(Settings &s) { s.setDefaults(); }
inline bool saveSettings(const Settings &s) { return true; }
#endif

// ---------- Wi-Fi settings, kept apart so "Defaults" doesn't drop the network ----------

struct WifiConfig
{
  char ssid[33];       // network to join; empty = use the one in LogoSign.ino
  char password[65];
  char apSsid[33];     // own access point; empty = use the one in LogoSign.ino
  char apPassword[65];
};

#ifdef ARDUINO
inline void loadWifi(WifiConfig &w)
{
  memset(&w, 0, sizeof(w));
  Preferences p;
  if (!p.begin("logosign", true)) return;
  if (p.isKey("ssid")) p.getString("ssid", w.ssid, sizeof(w.ssid));
  if (p.isKey("pass")) p.getString("pass", w.password, sizeof(w.password));
  if (p.isKey("apssid")) p.getString("apssid", w.apSsid, sizeof(w.apSsid));
  if (p.isKey("appass")) p.getString("appass", w.apPassword, sizeof(w.apPassword));
  p.end();
}

inline bool saveWifi(const WifiConfig &w)
{
  Preferences p;
  if (!p.begin("logosign", false)) return false;
  bool ok = true;
  // putString returns 0 for an empty string, so empty ones are removed instead
  const char *keys[] = {"ssid", "pass", "apssid", "appass"};
  const char *vals[] = {w.ssid, w.password, w.apSsid, w.apPassword};
  for (int i = 0; i < 4; i++)
  {
    if (vals[i][0]) ok &= p.putString(keys[i], vals[i]) > 0;
    else if (p.isKey(keys[i])) p.remove(keys[i]);
  }
  p.end();
  return ok;
}
#else
inline void loadWifi(WifiConfig &w) { memset(&w, 0, sizeof(w)); }
inline bool saveWifi(const WifiConfig &) { return true; }
#endif
