#pragma once
// Everything that can be changed while the sign runs, from the web page or here.
#include <stdint.h>
#include <string.h>
#include <stdio.h>

enum LogoMode : uint8_t
{
  MODE_SPIN = 0,   // turns all the way around
  MODE_FILL = 1,   // as large as fits, facing forward with some left/right swing
  MODE_BOUNCE = 2  // smaller, bouncing off the edges, facing forward with some swing
};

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
  char message[40];       // large text line

  static const uint8_t VERSION = 1;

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
    strcpy(message, "WELCOME");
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
    title[sizeof(title) - 1] = 0;
    message[sizeof(message) - 1] = 0;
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
    if (p.getBytes("settings", &stored, sizeof(stored)) == sizeof(stored) && stored.version == Settings::VERSION)
      s = stored;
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
