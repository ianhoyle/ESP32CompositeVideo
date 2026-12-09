// LogoSign: a 3D logo on a composite TV with a "technical" status overlay,
// controlled from a phone over Wi-Fi. For the ESP32-C6 with the 4-bit resistor DAC (see README.md).
// Based on bitluni's ESP32CompositeVideo.

// ================= configuration =================

// PAL or NTSC, to match the TV
#define VIDEO_STANDARD CompositeOutput::NTSC

// DAC pins, least significant bit first
const int DAC_PINS[4] = {18, 19, 20, 21};

// Wi-Fi control page. Set to 0 to run without Wi-Fi (settings then come from Settings.h defaults).
#ifndef ENABLE_WIFI
#define ENABLE_WIFI 1
#endif
// To join an existing network, fill these in. Left empty (or if it can't connect within
// 15 seconds), the sign opens its own access point instead.
const char *WIFI_SSID = "";
const char *WIFI_PASSWORD = "";
// The sign's own access point. The password must be at least 8 characters: change it.
const char *AP_SSID = "LogoSign";
const char *AP_PASSWORD = "changeme123";
// Password for the control page (user name "admin"). Empty = no password.
const char *WEB_PASSWORD = "";
// The page is also at http://logosign.local on networks that support mDNS
const char *HOSTNAME = "logosign";
// Holding this button for 5 seconds forgets the Wi-Fi saved from the page and reboots.
// GPIO 9 is the BOOT button on ESP32-C6 boards. -1 = off.
const int WIFI_RESET_PIN = 9;
// The page's Wi-Fi section can override the network and access point set above.

// =================================================

#include "CompositeOutput.h"
#include "CompositeGraphics.h"
#include "Mesh.h"
#include "Matrix.h"
#include "font6x8.h"
#include "Settings.h"
#include "MessageFonts.h"
#include <time.h>
#include <ctype.h>
#include <sys/time.h>
#include <esp_sleep.h>

#include "LogoMesh.h"

// asking for more than fits gives the largest picture the standard allows
CompositeOutput composite(VIDEO_STANDARD, 1000, 1000, DAC_PINS);
//the triangle sorting buffer only needs as many entries as the logo has triangles
CompositeGraphics graphics(1000, 1000, LOGO_MESH::triangleCount);
Mesh<CompositeGraphics> logo(LOGO_MESH::vertexCount, LOGO_MESH::vertices, 0, 0, LOGO_MESH::triangleCount, LOGO_MESH::triangles, LOGO_MESH::triangleNormals);
Font<CompositeGraphics> font(6, 8, font6x8::pixels);

Settings settings;

struct Stats
{
  float fps;
  float renderMs;
  int trianglesDrawn;
  uint32_t fields;
  float fieldRate;
  float temperature;
  uint32_t edgeHits;
  uint32_t cornerHits;
  uint32_t frames;
} stats;

// ---------- clock and power, used by the web page ----------

bool clockValid()
{
  return time(nullptr) > 1700000000; // set by NTP or the browser
}

// mode 1: 12-hour, 2: 24-hour. False if the time isn't known yet.
bool formatClock(char *buf, size_t n, int mode)
{
  if (!clockValid()) return false;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  if (mode == 1)
    snprintf(buf, n, "%d:%02d:%02d %s", t.tm_hour % 12 ? t.tm_hour % 12 : 12, t.tm_min, t.tm_sec, t.tm_hour < 12 ? "AM" : "PM");
  else
    snprintf(buf, n, "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
  return true;
}

PowerAction powerAction = POWER_NONE;
unsigned long powerActionAt = 0;

// done a moment later, so the web page gets its answer and the TV shows what is happening
void requestPower(PowerAction a)
{
  powerAction = a;
  powerActionAt = millis() + 1500;
}

#include "WebControl.h"

// ---------- logo geometry ----------

// camera: focal length in pixels and distance. A long lens keeps the perspective mild.
const float FOCAL = 1000;
const float DISTANCE = 20;

float logoMaxX, logoMaxY, logoMaxZ;

void measureLogo()
{
  logoMaxX = logoMaxY = logoMaxZ = 0.001;
  for (int i = 0; i < LOGO_MESH::vertexCount; i++)
  {
    logoMaxX = max(logoMaxX, fabsf(LOGO_MESH::vertices[i][0]));
    logoMaxY = max(logoMaxY, fabsf(LOGO_MESH::vertices[i][1]));
    logoMaxZ = max(logoMaxZ, fabsf(LOGO_MESH::vertices[i][2]));
  }
}

// largest logo scale whose projection stays inside a w x h pixel box for any
// left/right turn up to maxYaw and up/down tilt up to maxPitch (radians)
float fitScale(float w, float h, float maxYaw, float maxPitch)
{
  float kx = FOCAL * composite.pixelAspect;
  float best = 1e9;
  for (int i = 0; i <= 12; i++)
  {
    float a = maxYaw * i / 12;
    float width = logoMaxX * cosf(a) + logoMaxZ * sinf(a);  // half-width after turning
    float depth = logoMaxX * sinf(a) + logoMaxZ * cosf(a);  // how far the nearest point comes forward
    float height = logoMaxY * cosf(maxPitch) + depth * sinf(maxPitch);
    float sx = (w / 2) * DISTANCE / (width * kx + depth * w / 2);
    float sy = (h / 2) * DISTANCE / (height * FOCAL + depth * h / 2);
    best = min(best, min(sx, sy));
  }
  return best;
}

// half-size in pixels of the logo at a scale, worst case over the same turns
void projectedHalfSize(float scale, float maxYaw, float maxPitch, float &hw, float &hh)
{
  float kx = FOCAL * composite.pixelAspect;
  hw = hh = 0;
  for (int i = 0; i <= 12; i++)
  {
    float a = maxYaw * i / 12;
    float width = logoMaxX * cosf(a) + logoMaxZ * sinf(a);
    float depth = logoMaxX * sinf(a) + logoMaxZ * cosf(a);
    float height = logoMaxY * cosf(maxPitch) + depth * sinf(maxPitch);
    float z = DISTANCE - depth * scale;
    hw = max(hw, width * scale * kx / z);
    hh = max(hh, height * scale * FOCAL / z);
  }
}

// draws the logo centered on screen pixel (px, py)
void drawLogo(float px, float py, float scale, float yaw, float pitch)
{
  float cx = graphics.xres / 2, cy = graphics.yres / 2;
  // the projection mirrors x and y, so screen offsets turn into negative world offsets
  float wx = (cx - px) * DISTANCE / (FOCAL * composite.pixelAspect);
  float wy = (cy - py) * DISTANCE / FOCAL;
  Matrix projection = Matrix::translation(cx, cy, 0) * Matrix::scaling(FOCAL * composite.pixelAspect, FOCAL, FOCAL) * Matrix::perspective(90, 1, 10);
  Matrix rotation = Matrix::rotation(pitch, 1, 0, 0) * Matrix::rotation(yaw, 0, 1, 0);
  Matrix m = projection * Matrix::translation(wx, wy, DISTANCE) * rotation * Matrix::scaling(scale);
  logo.transform(m, rotation);
  logo.drawTriangles(graphics, settings.logoBrightness, 0.3);
  stats.trianglesDrawn = graphics.triangleCount;
  graphics.flush();
}

// ---------- text ----------

int textColor, dimColor, faintColor;

void text(int x, int y, const char *s, int color)
{
  graphics.setTextColor(color);
  graphics.setCursor(x, y);
  graphics.print(s);
}

// text cut to fit maxChars
void textClip(int x, int y, const char *s, int color, int maxChars)
{
  char buf[96];
  snprintf(buf, sizeof(buf), "%.*s", max(0, min(maxChars, (int)sizeof(buf) - 1)), s);
  text(x, y, buf, color);
}

#include "MessageText.h"

// ---------- overlay pieces ----------

const int GRAPH_SAMPLES = 64;
float renderHistory[GRAPH_SAMPLES];
int historyPos = 0;

void drawGrid(int x0, int y0, int x1, int y1)
{
  const int step = 20;
  int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
  // lines through the center, dotted
  for (int y = cy - ((cy - y0) / step) * step; y < y1; y += step)
    for (int x = x0; x < x1; x += 3)
      graphics.dot(x, y, faintColor);
  for (int x = cx - ((cx - x0) / step) * step; x < x1; x += step)
    for (int y = y0; y < y1; y += 3)
      graphics.dot(x, y, faintColor);
}

void drawBrackets(int x0, int y0, int x1, int y1)
{
  const int l = 10;
  int c = dimColor;
  graphics.fillRect(x0, y0, l, 1, c); graphics.fillRect(x0, y0, 1, l, c);
  graphics.fillRect(x1 - l, y0, l, 1, c); graphics.fillRect(x1 - 1, y0, 1, l, c);
  graphics.fillRect(x0, y1 - 1, l, 1, c); graphics.fillRect(x0, y1 - l, 1, l, c);
  graphics.fillRect(x1 - l, y1 - 1, l, 1, c); graphics.fillRect(x1 - 1, y1 - l, 1, l, c);
}

void drawGraph(int x, int y, int w, int h)
{
  graphics.rect(x, y, w, h, faintColor);
  // bar height: render time, full height = 50 ms
  for (int i = 0; i < GRAPH_SAMPLES && i < w - 2; i++)
  {
    float ms = renderHistory[(historyPos + i) % GRAPH_SAMPLES];
    int bh = (int)(ms * (h - 2) / 50);
    if (bh > h - 2) bh = h - 2;
    if (bh > 0)
      graphics.fillRect(x + 1 + i, y + h - 1 - bh, 1, bh, dimColor);
  }
  text(x + 2, y + 2, "RENDER MS", dimColor);
}

void formatUptime(char *buf, size_t n)
{
  unsigned long s = millis() / 1000;
  snprintf(buf, n, "T+%02lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60);
}

// ---------- frame ----------

float bounceX = -1, bounceY = -1, bounceVX = 1, bounceVY = 1;
unsigned long lastEdgeX = 0, lastEdgeY = 0;

void drawLogoArea(float t, float dt, int left, int top, int right, int bottom);

void drawFrame(float t, float dt)
{
  int bg = settings.background;
  bool light = bg > 27;
  textColor = light ? 4 : 50;
  dimColor = light ? max(0, bg - 22) : min(54, bg + 24);
  faintColor = light ? max(0, bg - 8) : min(54, bg + 10);

  int left = settings.marginX, right = graphics.xres - settings.marginX;
  int top = settings.marginY, bottom = graphics.yres - settings.marginY;
  char buf[96];

  graphics.begin(bg);

  // top bar
  if (settings.showTopBar)
  {
    if ((millis() / 500) & 1)
      graphics.fillRect(left, top + 2, 4, 4, textColor);
    // right side: clock and/or run time
    char info[40] = "";
    if (settings.clockMode)
    {
      if (!formatClock(info, sizeof(info), settings.clockMode))
        strcpy(info, settings.clockMode == 1 ? "--:--:-- --" : "--:--:--");
    }
    if (settings.showUptime)
    {
      char up[16];
      formatUptime(up, sizeof(up));
      if (info[0]) strcat(info, "  ");
      strcat(info, up);
    }
    int infoX = right - (int)strlen(info) * 6;
    textClip(left + 8, top, settings.title, textColor, (infoX - left - 14) / 6);
    text(infoX, top, info, textColor);
    graphics.fillRect(left, top + 10, right - left, 1, dimColor);
    top += 13;
  }

  // debug block at the bottom
  const int debugLines = 4;
  int graphW = settings.showGraph ? GRAPH_SAMPLES + 2 : 0;
  if (settings.showDebug || settings.showGraph)
  {
    int y0 = bottom - debugLines * 9;
    graphics.fillRect(left, y0 - 3, right - left, 1, dimColor);
    if (settings.showGraph)
      drawGraph(right - graphW, y0, graphW, debugLines * 9 - 1);
    if (settings.showDebug)
    {
      int chars = (right - left - (graphW ? graphW + 6 : 0)) / 6;
      char net[48];
      networkStatus(net, sizeof(net));
      static const char *modeNames[] = {"SPIN", "FILL", "BOUNCE"};
      snprintf(buf, sizeof(buf), "FPS %4.1f RND %4.1fMS TRI %d/%d MODE %s",
        stats.fps, stats.renderMs, stats.trianglesDrawn, LOGO_MESH::triangleCount, modeNames[settings.mode]);
      textClip(left, y0, buf, textColor, chars);
      snprintf(buf, sizeof(buf), "%s %dP %5.2fKHZ %5.2fHZ DAC4B 8MSPS",
        composite.properties.lines == 262 ? "NTSC" : "PAL", composite.properties.lines == 262 ? 240 : 288,
        stats.fieldRate * composite.properties.lines / 1000, stats.fieldRate);
      textClip(left, y0 + 9, buf, textColor, chars);
      snprintf(buf, sizeof(buf), "FLD %07lu HEAP %luK MIN %luK %.0fC",
        (unsigned long)stats.fields, (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(ESP.getMinFreeHeap() / 1024), stats.temperature);
      textClip(left, y0 + 18, buf, textColor, chars);
      if (settings.mode == MODE_BOUNCE)
        snprintf(buf, sizeof(buf), "%s %s EDGE %lu CORNER %lu", ESP.getChipModel(), net, (unsigned long)stats.edgeHits, (unsigned long)stats.cornerHits);
      else
        snprintf(buf, sizeof(buf), "%s %luMHZ %s %s", ESP.getChipModel(), (unsigned long)getCpuFrequencyMhz(), net, LOGO_NAME);
      textClip(left, y0 + 27, buf, dimColor, chars);
    }
    bottom = y0 - 6;
  }

  // message: top and bottom take room from the logo, center is drawn over it
  static char msgText[sizeof(settings.msg)];
  MessageLayout message;
  message.count = 0;
  if (settings.showMessage && settings.msg[0])
  {
    snprintf(msgText, sizeof(msgText), "%s", settings.msg);
    if (settings.msgCaps)
      for (char *c = msgText; *c; c++) *c = toupper(*c);
    if (settings.msgPos == MSG_CENTER)
      layoutMessage(message, msgText, right - left - 16, bottom - top - 16);
    else
      layoutMessage(message, msgText, right - left, (bottom - top) / 2);
    if (settings.msgPos == MSG_TOP)
    {
      drawMessage(message, (left + right) / 2, top + 2, textColor);
      top += message.height + 6;
    }
    else if (settings.msgPos == MSG_BOTTOM)
    {
      drawMessage(message, (left + right) / 2, bottom - message.height, textColor);
      bottom -= message.height + 6;
    }
  }

  if (settings.showGrid)
    drawGrid(left, top, right, bottom);
  if (settings.showBrackets)
    drawBrackets(left, top, right, bottom);
  drawLogoArea(t, dt, left, top, right, bottom);

  if (message.count && settings.msgPos == MSG_CENTER)
  {
    // on a box so it reads over the logo
    int cx = (left + right) / 2, cy = (top + bottom) / 2;
    int pad = 4 * settings.msgSize;
    int bx = cx - message.width / 2 - pad, by = cy - message.height / 2 - pad;
    int bw = message.width + 2 * pad, bh = message.height + 2 * pad;
    graphics.fillRect(bx, by, bw, bh, bg);
    graphics.rect(bx, by, bw, bh, dimColor);
    drawMessage(message, cx, cy - message.height / 2, textColor);
  }
}

void drawLogoArea(float t, float dt, int left, int top, int right, int bottom)
{
  int areaW = right - left, areaH = bottom - top;
  if (areaW < 20 || areaH < 20)
    return;
  // a little room so the logo doesn't touch the brackets
  float fitW = areaW - 8, fitH = areaH - 8;
  float cx = (left + right) / 2.0f, cy = (top + bottom) / 2.0f;
  float speed = settings.speed / 100.0f;
  float swing = settings.swing * (float)M_PI / 180;
  float wobble = 0.06f; // slight up/down nod

  if (settings.mode == MODE_SPIN)
  {
    const float tilt = 0.2f;
    float scale = fitScale(fitW, fitH, M_PI / 2, tilt);
    drawLogo(cx, cy, scale, t * 0.8f * speed, -tilt);
    return;
  }

  float yaw = swing * sinf(t * 0.7f * speed);
  float pitch = wobble * sinf(t * 0.45f * speed);

  if (settings.mode == MODE_FILL)
  {
    float scale = fitScale(fitW, fitH, swing, wobble);
    drawLogo(cx, cy, scale, yaw, pitch);
    return;
  }

  // bounce
  float scale = fitScale(fitW, fitH, swing, wobble) * settings.bounceSize / 100.0f;
  float hw, hh;
  projectedHalfSize(scale, swing, wobble, hw, hh);
  float minX = left + 4 + hw, maxX = right - 4 - hw;
  float minY = top + 4 + hh, maxY = bottom - 4 - hh;
  if (bounceX < 0)
  {
    bounceX = cx;
    bounceY = cy;
  }
  // pixels per second; x is scaled so the motion looks diagonal on a 4:3 screen
  bounceX += bounceVX * 55 * composite.pixelAspect * speed * dt;
  bounceY += bounceVY * 40 * speed * dt;
  unsigned long now = millis();
  bool hitX = false, hitY = false;
  if (maxX <= minX) bounceX = cx;
  else if (bounceX < minX) { bounceX = minX; bounceVX = 1; hitX = true; }
  else if (bounceX > maxX) { bounceX = maxX; bounceVX = -1; hitX = true; }
  if (maxY <= minY) bounceY = cy;
  else if (bounceY < minY) { bounceY = minY; bounceVY = 1; hitY = true; }
  else if (bounceY > maxY) { bounceY = maxY; bounceVY = -1; hitY = true; }
  // hitting both walls within a tenth of a second counts as a corner
  if (hitX)
  {
    stats.edgeHits++;
    if (lastEdgeY && now - lastEdgeY < 100) { stats.cornerHits++; lastEdgeY = 0; }
    else lastEdgeX = now;
  }
  if (hitY)
  {
    stats.edgeHits++;
    if (lastEdgeX && now - lastEdgeX < 100) { stats.cornerHits++; lastEdgeX = 0; }
    else lastEdgeY = now;
  }
  drawLogo(bounceX, bounceY, scale, yaw, pitch);
}

// ---------- power, time zone, reset button ----------

// a full screen of text, for the moments before a reboot or shutdown
void statusScreen(const char *line1, const char *line2)
{
  graphics.begin(0);
  const MessageFont &f = *messageFonts[2];
  TextLine l1 = {line1, (int)strlen(line1), 0}, l2 = {line2, (int)strlen(line2), 0};
  for (int i = 0; i < l1.n; i++) l1.w += f.widths[glyphIndex(line1[i])];
  for (int i = 0; i < l2.n; i++) l2.w += f.widths[glyphIndex(line2[i])];
  drawTextLine(graphics.xres / 2 - l1.w, graphics.yres / 2 - f.height * 2, l1, f, 2, 50);
  drawTextLine(graphics.xres / 2 - l2.w / 2, graphics.yres / 2 + 8, l2, f, 1, 30);
  graphics.end();
  graphics.begin(0); // second buffer too, so the picture holds still
  drawTextLine(graphics.xres / 2 - l1.w, graphics.yres / 2 - f.height * 2, l1, f, 2, 50);
  drawTextLine(graphics.xres / 2 - l2.w / 2, graphics.yres / 2 + 8, l2, f, 1, 30);
  graphics.end();
}

void doPowerAction()
{
  if (powerAction == POWER_REBOOT)
  {
    statusScreen("REBOOTING", "back in a few seconds");
    delay(300);
    ESP.restart();
  }
  statusScreen("SHUTDOWN", "press reset or reconnect power to start");
  delay(1500);
  networkStop();
  // with no wake-up source the chip sleeps until reset or power is cycled.
  // The video stops, so the TV shows "no signal".
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start();
}

void applyTimezone()
{
  static char applied[sizeof(settings.timezone)] = "";
  if (strcmp(applied, settings.timezone))
  {
    strcpy(applied, settings.timezone);
    setenv("TZ", applied, 1);
    tzset();
  }
}

void checkWifiResetButton()
{
  static unsigned long pressedSince = 0;
  if (WIFI_RESET_PIN < 0 || !ENABLE_WIFI) return;
  if (digitalRead(WIFI_RESET_PIN) == HIGH)
  {
    pressedSince = 0;
    return;
  }
  if (!pressedSince) pressedSince = millis();
  if (millis() - pressedSince > 5000)
  {
    statusScreen("WI-FI RESET", "back to the settings in LogoSign.ino");
    networkForget();
    delay(1500);
    ESP.restart();
  }
}

// ---------- setup / loop ----------

void setup()
{
  Serial.begin(115200);
  loadSettings(settings);
  if (!composite.init())
    Serial.println("composite output failed to start (out of memory or PARLIO unavailable)");
  if (!graphics.init(composite))
    Serial.println("not enough memory for the triangle buffer");
  graphics.setFont(font);
  measureLogo();
  applyTimezone();
  if (WIFI_RESET_PIN >= 0)
    pinMode(WIFI_RESET_PIN, INPUT_PULLUP);
  Serial.printf("picture %dx%d, logo %d triangles, free heap %lu\n", graphics.xres, graphics.yres, LOGO_MESH::triangleCount, (unsigned long)ESP.getFreeHeap());
  networkStart();
}

void loop()
{
  static unsigned long last = 0, lastSecond = 0;
  static uint32_t fieldsAtSecond = 0;
  static float animationTime = 0;
  unsigned long start = millis();
  float dt = last ? (start - last) / 1000.0f : 0;
  if (dt > 0.2f) dt = 0.2f; // don't jump after a pause
  last = start;
  animationTime += dt;

  drawFrame(animationTime, dt);

  float renderMs = millis() - start;
  graphics.end(); // waits for the TV to finish showing the previous frame

  // statistics
  stats.frames++;
  renderHistory[historyPos] = renderMs;
  historyPos = (historyPos + 1) % GRAPH_SAMPLES;
  stats.renderMs = stats.renderMs * 0.9f + renderMs * 0.1f;
  if (dt > 0)
    stats.fps = stats.fps * 0.9f + (1 / dt) * 0.1f;
  stats.fields = composite.fieldsStarted;
  if (start - lastSecond >= 1000)
  {
    if (lastSecond)
      stats.fieldRate = (stats.fields - fieldsAtSecond) * 1000.0f / (start - lastSecond);
    fieldsAtSecond = stats.fields;
    lastSecond = start;
    stats.temperature = temperatureRead();
  }

  networkHandle();
  applyTimezone();
  checkWifiResetButton();
  if (powerAction != POWER_NONE && (long)(millis() - powerActionAt) >= 0)
    doPowerAction();
}
