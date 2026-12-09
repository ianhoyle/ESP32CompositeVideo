#pragma once
// Wi-Fi and the control page. Changes apply immediately; "Save" makes them survive a restart.

#if ENABLE_WIFI
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>

WebServer server(80);
bool accessPointMode = false;

static const char PAGE[] = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>LogoSign</title>
<style>
body{background:#0b0e10;color:#cfe;font:15px monospace;margin:0;padding:12px;max-width:520px}
h1{font-size:18px;color:#7fd;margin:4px 0 12px}
fieldset{border:1px solid #2a3a3a;margin:0 0 12px;padding:8px 10px}
legend{color:#7fd}
label{display:flex;justify-content:space-between;align-items:center;padding:5px 0;gap:10px}
input[type=range]{flex:1}
input[type=text],select{background:#111a1c;color:#cfe;border:1px solid #2a3a3a;font:inherit;padding:4px;flex:1}
input[type=checkbox]{width:22px;height:22px}
button{background:#163;color:#cfe;border:1px solid #3a6;font:inherit;padding:8px 14px;margin-right:8px}
#stats{white-space:pre;color:#8a9;font-size:13px}
.v{min-width:3em;text-align:right;color:#7fd}
</style></head><body>
<h1>&#9632; LOGOSIGN CONTROL</h1>
<fieldset><legend>LOGO</legend>
<label>Mode <select id="mode"><option value="1">Fill screen</option><option value="2">Bounce</option><option value="0">Spin</option></select></label>
<label>Speed <input type="range" id="speed" min="10" max="250"><span class="v" id="speed_v"></span></label>
<label>Swing &deg; <input type="range" id="swing" min="0" max="60"><span class="v" id="swing_v"></span></label>
<label>Bounce size % <input type="range" id="bounceSize" min="15" max="90"><span class="v" id="bounceSize_v"></span></label>
<label>Brightness <input type="range" id="logoBrightness" min="0" max="54"><span class="v" id="logoBrightness_v"></span></label>
<label>Background <input type="range" id="background" min="0" max="54"><span class="v" id="background_v"></span></label>
</fieldset>
<fieldset><legend>VISIBLE</legend>
<label>Top bar <input type="checkbox" id="showTopBar"></label>
<label>Debug text <input type="checkbox" id="showDebug"></label>
<label>Render graph <input type="checkbox" id="showGraph"></label>
<label>Grid <input type="checkbox" id="showGrid"></label>
<label>Corner brackets <input type="checkbox" id="showBrackets"></label>
<label>Message <input type="checkbox" id="showMessage"></label>
</fieldset>
<fieldset><legend>TEXT</legend>
<label>Top bar <input type="text" id="title" maxlength="23"></label>
<label>Message <input type="text" id="message" maxlength="39"></label>
</fieldset>
<fieldset><legend>SCREEN EDGES</legend>
<label>Left/right margin <input type="range" id="marginX" min="0" max="60"><span class="v" id="marginX_v"></span></label>
<label>Top/bottom margin <input type="range" id="marginY" min="0" max="40"><span class="v" id="marginY_v"></span></label>
</fieldset>
<p><button onclick="post('/api/save')">Save</button><button onclick="if(confirm('Back to defaults? (not saved until you press Save)'))post('/api/reset')">Defaults</button></p>
<p style="color:#8a9;font-size:12px">Changes show right away. Save keeps them after a restart (the TV picture glitches for a moment while saving).</p>
<fieldset><legend>STATUS</legend><div id="stats">...</div></fieldset>
<script>
const $=id=>document.getElementById(id);
const fields=["mode","speed","swing","bounceSize","logoBrightness","background","showTopBar","showDebug","showGraph","showGrid","showBrackets","showMessage","title","message","marginX","marginY"];
function show(s){for(const f of fields){const e=$(f);if(e.type=="checkbox")e.checked=!!s[f];else e.value=s[f];if($(f+"_v"))$(f+"_v").textContent=s[f];}}
function stats(st){$("stats").textContent=Object.entries(st).map(([k,v])=>k.padEnd(14)+v).join("\n");}
async function post(url,body){const r=await fetch(url,{method:"POST",body:body||new URLSearchParams()});const j=await r.json();if(j.settings)show(j.settings);if(j.saved!==undefined)alert(j.saved?"Saved":"Save failed");}
for(const f of fields){const e=$(f);const ev=e.type=="text"?"change":"input";e.addEventListener(ev,()=>{const p=new URLSearchParams();p.set(f,e.type=="checkbox"?(e.checked?1:0):e.value);if($(f+"_v"))$(f+"_v").textContent=e.value;post("/api/set",p);});}
async function poll(){try{const j=await (await fetch("/api/state")).json();stats(j.stats);}catch(e){$("stats").textContent="connection lost";}setTimeout(poll,1500);}
fetch("/api/state").then(r=>r.json()).then(j=>{show(j.settings);stats(j.stats);poll();});
</script></body></html>)HTML";

// writes s as a JSON string (quotes included)
void jsonString(String &out, const char *s)
{
  out += '"';
  for (; *s; s++)
  {
    if (*s == '"' || *s == '\\') { out += '\\'; out += *s; }
    else if ((unsigned char)*s < 32) out += ' ';
    else out += *s;
  }
  out += '"';
}

void networkStatus(char *buf, size_t n);

String stateJson()
{
  const Settings &s = settings;
  char tmp[160];
  String out = "{\"settings\":{";
  snprintf(tmp, sizeof(tmp), "\"mode\":%d,\"speed\":%d,\"swing\":%d,\"bounceSize\":%d,\"logoBrightness\":%d,\"background\":%d,",
    s.mode, s.speed, s.swing, s.bounceSize, s.logoBrightness, s.background);
  out += tmp;
  snprintf(tmp, sizeof(tmp), "\"showTopBar\":%d,\"showDebug\":%d,\"showGraph\":%d,\"showGrid\":%d,\"showBrackets\":%d,\"showMessage\":%d,\"marginX\":%d,\"marginY\":%d,",
    s.showTopBar, s.showDebug, s.showGraph, s.showGrid, s.showBrackets, s.showMessage, s.marginX, s.marginY);
  out += tmp;
  out += "\"title\":"; jsonString(out, s.title);
  out += ",\"message\":"; jsonString(out, s.message);
  out += "},\"stats\":{";
  char net[48];
  networkStatus(net, sizeof(net));
  unsigned long up = millis() / 1000;
  snprintf(tmp, sizeof(tmp), "\"fps\":\"%.1f\",\"render ms\":\"%.1f\",\"triangles\":\"%d / %d\",\"field rate\":\"%.2f Hz\",",
    stats.fps, stats.renderMs, stats.trianglesDrawn, LOGO_MESH::triangleCount, stats.fieldRate);
  out += tmp;
  snprintf(tmp, sizeof(tmp), "\"picture\":\"%dx%d\",\"free heap\":\"%lu (min %lu)\",\"temperature\":\"%.1f C\",\"uptime\":\"%lu:%02lu:%02lu\",",
    graphics.xres, graphics.yres, (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(), stats.temperature, up / 3600, (up / 60) % 60, up % 60);
  out += tmp;
  snprintf(tmp, sizeof(tmp), "\"edge hits\":\"%lu\",\"corner hits\":\"%lu\",\"network\":", (unsigned long)stats.edgeHits, (unsigned long)stats.cornerHits);
  out += tmp;
  jsonString(out, net);
  out += "}}";
  return out;
}

bool authorized()
{
  if (WEB_PASSWORD[0] && !server.authenticate("admin", WEB_PASSWORD))
  {
    server.requestAuthentication();
    return false;
  }
  return true;
}

void setByte(const char *name, uint8_t &field)
{
  if (server.hasArg(name))
    field = (uint8_t)constrain(server.arg(name).toInt(), 0, 255);
}

void setText(const char *name, char *field, size_t size)
{
  if (!server.hasArg(name)) return;
  String v = server.arg(name);
  v.toUpperCase(); // the font's lowercase letters are hard to read on a TV
  snprintf(field, size, "%s", v.c_str());
}

void handleSet()
{
  if (!authorized()) return;
  Settings &s = settings;
  setByte("mode", s.mode);
  setByte("speed", s.speed);
  setByte("swing", s.swing);
  setByte("bounceSize", s.bounceSize);
  setByte("logoBrightness", s.logoBrightness);
  setByte("background", s.background);
  setByte("showTopBar", s.showTopBar);
  setByte("showDebug", s.showDebug);
  setByte("showGraph", s.showGraph);
  setByte("showGrid", s.showGrid);
  setByte("showBrackets", s.showBrackets);
  setByte("showMessage", s.showMessage);
  setByte("marginX", s.marginX);
  setByte("marginY", s.marginY);
  setText("title", s.title, sizeof(s.title));
  setText("message", s.message, sizeof(s.message));
  s.clamp();
  server.send(200, "application/json", stateJson());
}

void networkStart()
{
  WiFi.setHostname(HOSTNAME);
  bool connected = false;
  if (WIFI_SSID[0])
  {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.printf("joining %s", WIFI_SSID);
    // keep the picture alive while waiting
    for (int i = 0; i < 150 && WiFi.status() != WL_CONNECTED; i++)
    {
      delay(100);
      if (i % 10 == 0) Serial.print('.');
    }
    connected = WiFi.status() == WL_CONNECTED;
    Serial.println(connected ? " connected" : " failed, starting access point");
  }
  if (!connected)
  {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    accessPointMode = true;
  }
  WiFi.setSleep(false); // quicker page responses
  MDNS.begin(HOSTNAME);
  MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, []() {
    if (authorized()) server.send(200, "text/html", PAGE);
  });
  server.on("/api/state", HTTP_GET, []() {
    if (authorized()) server.send(200, "application/json", stateJson());
  });
  server.on("/api/set", HTTP_POST, handleSet);
  server.on("/api/save", HTTP_POST, []() {
    if (!authorized()) return;
    bool ok = saveSettings(settings);
    server.send(200, "application/json", ok ? "{\"saved\":true}" : "{\"saved\":false}");
  });
  server.on("/api/reset", HTTP_POST, []() {
    if (!authorized()) return;
    settings.setDefaults();
    server.send(200, "application/json", stateJson());
  });
  server.begin();

  char net[48];
  networkStatus(net, sizeof(net));
  Serial.printf("control page: http://%s/ (%s)\n",
    (accessPointMode ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str(), net);
}

void networkHandle()
{
  server.handleClient();
}

void networkStatus(char *buf, size_t n)
{
  if (accessPointMode)
    snprintf(buf, n, "AP %s CL%d", WiFi.softAPIP().toString().c_str(), WiFi.softAPgetStationNum());
  else if (WiFi.status() == WL_CONNECTED)
    snprintf(buf, n, "IP %s %dDBM", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  else
    snprintf(buf, n, "WIFI LOST");
}

#else

void networkStart() {}
void networkHandle() {}
void networkStatus(char *buf, size_t n) { snprintf(buf, n, "WIFI OFF"); }

#endif
