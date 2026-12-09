#pragma once
// Wi-Fi and the control page. Changes apply immediately; "Save" makes them survive a restart.
// Wi-Fi changes are saved separately and apply after a reboot.

#if ENABLE_WIFI
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <sys/time.h>

WebServer server(80);
bool accessPointMode = false;
WifiConfig wifiConfig;
char joinedSsid[33] = "";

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
input[type=text],input[type=password],select,textarea{background:#111a1c;color:#cfe;border:1px solid #2a3a3a;font:inherit;padding:4px;flex:1;min-width:0}
textarea{width:100%;box-sizing:border-box;height:4.5em;resize:vertical}
input[type=checkbox]{width:22px;height:22px}
button{background:#163;color:#cfe;border:1px solid #3a6;font:inherit;padding:8px 14px;margin:0 8px 6px 0}
button.warn{background:#511;border-color:#a44}
#stats{white-space:pre;color:#8a9;font-size:13px}
.v{min-width:3em;text-align:right;color:#7fd}
.note{color:#8a9;font-size:12px}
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
<fieldset><legend>TOP BAR</legend>
<label>Title <input type="text" id="title" maxlength="23"></label>
<label>Clock <select id="clockMode"><option value="0">Off</option><option value="1">12-hour</option><option value="2">24-hour</option></select></label>
<label>Run time (T+) <input type="checkbox" id="showUptime"></label>
<label>Time zone <select id="tzPick">
<option value="EST5EDT,M3.2.0,M11.1.0">US Eastern</option>
<option value="CST6CDT,M3.2.0,M11.1.0">US Central</option>
<option value="MST7MDT,M3.2.0,M11.1.0">US Mountain</option>
<option value="MST7">US Arizona</option>
<option value="PST8PDT,M3.2.0,M11.1.0">US Pacific</option>
<option value="AKST9AKDT,M3.2.0,M11.1.0">Alaska</option>
<option value="HST10">Hawaii</option>
<option value="UTC0">UTC</option>
<option value="GMT0BST,M3.5.0/1,M10.5.0">UK / Ireland</option>
<option value="CET-1CEST,M3.5.0,M10.5.0/3">Central Europe</option>
<option value="EET-2EEST,M3.5.0/3,M10.5.0/4">Eastern Europe</option>
<option value="IST-5:30">India</option>
<option value="CST-8">China</option>
<option value="JST-9">Japan</option>
<option value="AEST-10AEDT,M10.1.0,M4.1.0/3">Sydney / Melbourne</option>
<option value="NZST-12NZDT,M9.5.0,M4.1.0/3">New Zealand</option>
<option value="">Other (type below)</option>
</select></label>
<label>TZ string <input type="text" id="timezone" maxlength="47"></label>
<div class="note">The time comes from the internet when the sign has joined a network with internet access, otherwise from this phone each time the page opens.</div>
</fieldset>
<fieldset><legend>MESSAGE</legend>
<textarea id="msg" maxlength="127" placeholder="Message (Enter for a new line)"></textarea>
<label>Position <select id="msgPos"><option value="0">Top</option><option value="1">Center (over the logo)</option><option value="2">Bottom</option></select></label>
<label>Font <select id="msgFont"><option value="0">System 6x8</option><option value="1">Mono</option><option value="2">Sans</option><option value="3">Sans big</option></select></label>
<label>Size <input type="range" id="msgSize" min="1" max="4"><span class="v" id="msgSize_v"></span></label>
<label>Word wrap <input type="checkbox" id="msgWrap"></label>
<label>All capitals <input type="checkbox" id="msgCaps"></label>
</fieldset>
<fieldset><legend>SCREEN EDGES</legend>
<label>Left/right margin <input type="range" id="marginX" min="0" max="60"><span class="v" id="marginX_v"></span></label>
<label>Top/bottom margin <input type="range" id="marginY" min="0" max="40"><span class="v" id="marginY_v"></span></label>
</fieldset>
<p><button onclick="post('/api/save')">Save</button><button onclick="if(confirm('Back to defaults? (not saved until you press Save)'))post('/api/reset')">Defaults</button></p>
<p class="note">Changes show right away. Save keeps them after a restart (the TV picture glitches for a moment while saving).</p>
<fieldset><legend>WI-FI</legend>
<div class="note" id="wifiNow">...</div>
<label>Join network <input type="text" id="wSsid" list="nets" maxlength="32" autocomplete="off"></label>
<datalist id="nets"></datalist>
<label>Password <input type="password" id="wPass" maxlength="64" placeholder="unchanged"></label>
<button onclick="scan()" id="scanBtn">Scan</button>
<label>Own access point <input type="text" id="wApSsid" maxlength="32"></label>
<label>AP password <input type="password" id="wApPass" maxlength="64" placeholder="unchanged"></label>
<p><button onclick="saveWifi()">Save &amp; reboot</button><button class="warn" onclick="forgetWifi()">Forget</button></p>
<div class="note">Leave "Join network" empty to always run as an access point. If the sign can't join within 15 s it opens its own access point. Forget goes back to the settings in LogoSign.ino; so does holding the BOOT button for 5 s. Passwords travel unencrypted over this page.</div>
</fieldset>
<fieldset><legend>POWER</legend>
<button onclick="power('reboot','Reboot the sign?')">Reboot</button>
<button class="warn" onclick="power('shutdown','Shut down? The sign stays off until you press its reset button or unplug it and plug it back in.')">Shut down</button>
</fieldset>
<fieldset><legend>STATUS</legend><div id="stats">...</div></fieldset>
<script>
const $=id=>document.getElementById(id);
const fields=["mode","speed","swing","bounceSize","logoBrightness","background","showTopBar","showDebug","showGraph","showGrid","showBrackets","showMessage","title","clockMode","showUptime","timezone","msg","msgPos","msgFont","msgSize","msgWrap","msgCaps","marginX","marginY"];
function syncTz(){const v=$("timezone").value;const o=[...$("tzPick").options].find(o=>o.value==v);$("tzPick").value=o?v:"";}
function show(s){for(const f of fields){const e=$(f);if(e.type=="checkbox")e.checked=!!s[f];else e.value=s[f];if($(f+"_v"))$(f+"_v").textContent=s[f];}syncTz();}
function stats(st){$("stats").textContent=Object.entries(st).map(([k,v])=>k.padEnd(14)+v).join("\n");}
async function post(url,body){const r=await fetch(url,{method:"POST",body:body||new URLSearchParams()});const j=await r.json();if(j.settings)show(j.settings);if(j.saved!==undefined)alert(j.saved?"Saved":"Save failed");if(j.error)alert(j.error);return j;}
function set(f,v){const p=new URLSearchParams();p.set(f,v);post("/api/set",p);}
for(const f of fields){const e=$(f);const typing=e.type=="text"||e.tagName=="TEXTAREA";e.addEventListener(typing?"change":"input",()=>{if($(f+"_v"))$(f+"_v").textContent=e.value;set(f,e.type=="checkbox"?(e.checked?1:0):e.value);if(f=="timezone")syncTz();});}
$("tzPick").addEventListener("input",()=>{if($("tzPick").value){$("timezone").value=$("tzPick").value;set("timezone",$("timezone").value);}else $("timezone").focus();});
function wifi(w){$("wifiNow").textContent=w.status;$("wSsid").value=w.ssid;$("wApSsid").value=w.apSsid;$("wPass").placeholder=w.hasPassword?"unchanged":"none";}
async function scan(){$("scanBtn").textContent="Scanning...";for(let i=0;i<40;i++){const j=await (await fetch("/api/scan")).json();if(j.networks){$("nets").innerHTML="";for(const n of j.networks){const o=document.createElement("option");o.value=n.ssid;o.label=n.rssi+" dBm"+(n.open?" open":"");$("nets").appendChild(o);}$("scanBtn").textContent="Scan ("+j.networks.length+" found, tap Join network)";return;}await new Promise(r=>setTimeout(r,500));}$("scanBtn").textContent="Scan failed";}
async function saveWifi(){const p=new URLSearchParams();p.set("ssid",$("wSsid").value);p.set("pass",$("wPass").value);p.set("apssid",$("wApSsid").value);p.set("appass",$("wApPass").value);if(!confirm("Save Wi-Fi and reboot?"))return;const j=await post("/api/wifi",p);if(j.ok)alert("Rebooting. "+j.hint);}
async function forgetWifi(){if(!confirm("Forget the saved Wi-Fi and reboot with the settings from LogoSign.ino?"))return;const j=await post("/api/wifi/forget");if(j.ok)alert("Rebooting. "+j.hint);}
async function power(what,question){if(!confirm(question))return;await post("/api/"+what);$("stats").textContent=what=="reboot"?"rebooting...":"shut down";}
async function poll(){try{const j=await (await fetch("/api/state")).json();stats(j.stats);}catch(e){$("stats").textContent="connection lost";}setTimeout(poll,1500);}
const tp=new URLSearchParams();tp.set("t",Date.now());fetch("/api/time",{method:"POST",body:tp});
fetch("/api/state").then(r=>r.json()).then(j=>{show(j.settings);stats(j.stats);poll();});
fetch("/api/wifi").then(r=>r.json()).then(wifi);
</script></body></html>)HTML";

// writes s as a JSON string (quotes included)
void jsonString(String &out, const char *s)
{
  out += '"';
  for (; *s; s++)
  {
    if (*s == '"' || *s == '\\') { out += '\\'; out += *s; }
    else if (*s == '\n') out += "\\n";
    else if ((unsigned char)*s < 32 || (unsigned char)*s > 126) out += ' ';
    else out += *s;
  }
  out += '"';
}

void networkStatus(char *buf, size_t n);

String stateJson()
{
  const Settings &s = settings;
  char tmp[192];
  String out = "{\"settings\":{";
  snprintf(tmp, sizeof(tmp), "\"mode\":%d,\"speed\":%d,\"swing\":%d,\"bounceSize\":%d,\"logoBrightness\":%d,\"background\":%d,",
    s.mode, s.speed, s.swing, s.bounceSize, s.logoBrightness, s.background);
  out += tmp;
  snprintf(tmp, sizeof(tmp), "\"showTopBar\":%d,\"showDebug\":%d,\"showGraph\":%d,\"showGrid\":%d,\"showBrackets\":%d,\"showMessage\":%d,\"marginX\":%d,\"marginY\":%d,",
    s.showTopBar, s.showDebug, s.showGraph, s.showGrid, s.showBrackets, s.showMessage, s.marginX, s.marginY);
  out += tmp;
  snprintf(tmp, sizeof(tmp), "\"clockMode\":%d,\"showUptime\":%d,\"msgPos\":%d,\"msgFont\":%d,\"msgSize\":%d,\"msgWrap\":%d,\"msgCaps\":%d,",
    s.clockMode, s.showUptime, s.msgPos, s.msgFont, s.msgSize, s.msgWrap, s.msgCaps);
  out += tmp;
  out += "\"title\":"; jsonString(out, s.title);
  out += ",\"timezone\":"; jsonString(out, s.timezone);
  out += ",\"msg\":"; jsonString(out, s.msg);
  out += "},\"stats\":{";
  char net[48], clock[24];
  networkStatus(net, sizeof(net));
  if (!formatClock(clock, sizeof(clock), 2)) strcpy(clock, "not set");
  unsigned long up = millis() / 1000;
  snprintf(tmp, sizeof(tmp), "\"fps\":\"%.1f\",\"render ms\":\"%.1f\",\"triangles\":\"%d / %d\",\"field rate\":\"%.2f Hz\",",
    stats.fps, stats.renderMs, stats.trianglesDrawn, LOGO_MESH::triangleCount, stats.fieldRate);
  out += tmp;
  snprintf(tmp, sizeof(tmp), "\"picture\":\"%dx%d\",\"free heap\":\"%lu (min %lu)\",\"temperature\":\"%.1f C\",\"uptime\":\"%lu:%02lu:%02lu\",\"time\":\"%s\",",
    graphics.xres, graphics.yres, (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(), stats.temperature, up / 3600, (up / 60) % 60, up % 60, clock);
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

// copies a text argument: printable ASCII only, new lines kept if allowed
void setText(const char *name, char *field, size_t size, bool upper, bool newlines)
{
  if (!server.hasArg(name)) return;
  String v = server.arg(name);
  size_t n = 0;
  for (size_t i = 0; i < v.length() && n + 1 < size; i++)
  {
    char c = v[i];
    if (c == '\n' && newlines) field[n++] = c;
    else if (c == '\t') field[n++] = ' ';
    else if (c >= 32 && c <= 126) field[n++] = upper ? toupper(c) : c;
  }
  field[n] = 0;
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
  setByte("clockMode", s.clockMode);
  setByte("showUptime", s.showUptime);
  setByte("msgPos", s.msgPos);
  setByte("msgFont", s.msgFont);
  setByte("msgSize", s.msgSize);
  setByte("msgWrap", s.msgWrap);
  setByte("msgCaps", s.msgCaps);
  // the 6x8 font's lowercase letters are hard to read on a TV, so the title is in capitals
  setText("title", s.title, sizeof(s.title), true, false);
  setText("timezone", s.timezone, sizeof(s.timezone), false, false);
  setText("msg", s.msg, sizeof(s.msg), false, true);
  s.clamp();
  server.send(200, "application/json", stateJson());
}

// the browser's clock, used when the internet time hasn't arrived
void handleTime()
{
  if (!authorized()) return;
  if (server.hasArg("t") && (accessPointMode || !clockValid()))
  {
    long long ms = atoll(server.arg("t").c_str());
    if (ms > 1600000000000LL)
    {
      timeval tv = {(time_t)(ms / 1000), (suseconds_t)((ms % 1000) * 1000)};
      settimeofday(&tv, nullptr);
    }
  }
  server.send(200, "application/json", "{}");
}

// the network to join: saved from the page, else the one in LogoSign.ino.
// A saved single space means "don't join" (no real network has that name).
const char *joinSsid(const WifiConfig &w)
{
  if (!w.ssid[0]) return WIFI_SSID;
  return strcmp(w.ssid, " ") ? w.ssid : "";
}
const char *joinPassword(const WifiConfig &w) { return w.ssid[0] ? w.password : WIFI_PASSWORD; }
const char *apSsid(const WifiConfig &w) { return w.apSsid[0] ? w.apSsid : AP_SSID; }
const char *apPassword(const WifiConfig &w) { return w.apPassword[0] ? w.apPassword : AP_PASSWORD; }

void handleWifiGet()
{
  if (!authorized()) return;
  char status[128];
  if (accessPointMode)
    snprintf(status, sizeof(status), "Now: own access point \"%s\" at %s%s", apSsid(wifiConfig), WiFi.softAPIP().toString().c_str(),
      joinSsid(wifiConfig)[0] ? " (couldn't join the network)" : "");
  else
    snprintf(status, sizeof(status), "Now: joined \"%s\" as %s", joinedSsid, WiFi.localIP().toString().c_str());
  String out = "{\"status\":";
  jsonString(out, status);
  out += ",\"ssid\":"; jsonString(out, joinSsid(wifiConfig));
  out += ",\"apSsid\":"; jsonString(out, apSsid(wifiConfig));
  out += joinPassword(wifiConfig)[0] ? ",\"hasPassword\":true}" : ",\"hasPassword\":false}";
  server.send(200, "application/json", out);
}

String rebootHint(const WifiConfig &w)
{
  String h;
  if (joinSsid(w)[0])
  {
    h += "It will try to join \"";
    h += joinSsid(w);
    h += "\" and, failing that, open the access point \"";
  }
  else
    h += "It will open the access point \"";
  h += apSsid(w);
  h += "\". The page is then at http://";
  h += HOSTNAME;
  h += ".local or the IP address shown on the TV.";
  return h;
}

void sendResult(bool ok, const String &message)
{
  String out = ok ? "{\"ok\":true,\"hint\":" : "{\"ok\":false,\"error\":";
  jsonString(out, message.c_str());
  out += "}";
  server.send(200, "application/json", out);
}

void handleWifiSet()
{
  if (!authorized()) return;
  WifiConfig w = wifiConfig;
  String ssid = server.arg("ssid"), pass = server.arg("pass"), ap = server.arg("apssid"), apPass = server.arg("appass");
  ssid.trim();
  ap.trim();
  if (ssid.length() > 32 || ap.length() > 32 || pass.length() > 64 || apPass.length() > 64)
    return sendResult(false, "Too long: names are at most 32 characters, passwords 64");
  if (pass.length() && pass.length() < 8)
    return sendResult(false, "A Wi-Fi password has at least 8 characters");
  if (apPass.length() && apPass.length() < 8)
    return sendResult(false, "The access point password needs at least 8 characters");
  // a blank password keeps the current one for the same network; a different network with a blank password is open
  String keep = joinPassword(wifiConfig);
  bool sameNetwork = ssid == joinSsid(wifiConfig);
  if (!ssid.length())
  {
    strcpy(w.ssid, " ");
    w.password[0] = 0;
  }
  else
  {
    snprintf(w.ssid, sizeof(w.ssid), "%s", ssid.c_str());
    snprintf(w.password, sizeof(w.password), "%s", pass.length() || !sameNetwork ? pass.c_str() : keep.c_str());
  }
  snprintf(w.apSsid, sizeof(w.apSsid), "%s", ap.length() ? ap.c_str() : AP_SSID);
  snprintf(w.apPassword, sizeof(w.apPassword), "%s", apPass.length() ? apPass.c_str() : apPassword(wifiConfig));
  if (!saveWifi(w))
    return sendResult(false, "Saving failed");
  sendResult(true, rebootHint(w));
  requestPower(POWER_REBOOT);
}

void networkForget()
{
  WifiConfig w;
  memset(&w, 0, sizeof(w));
  saveWifi(w);
}

void handleWifiForget()
{
  if (!authorized()) return;
  WifiConfig w;
  memset(&w, 0, sizeof(w));
  if (!saveWifi(w))
    return sendResult(false, "Saving failed");
  sendResult(true, rebootHint(w));
  requestPower(POWER_REBOOT);
}

// starts a scan on the first call; later calls return the list once it is done
void handleScan()
{
  if (!authorized()) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED)
  {
    WiFi.scanNetworks(true);
    n = WIFI_SCAN_RUNNING;
  }
  if (n == WIFI_SCAN_RUNNING)
    return server.send(200, "application/json", "{\"scanning\":true}");
  String out = "{\"networks\":[";
  int listed = 0;
  for (int i = 0; i < n; i++)
  {
    String name = WiFi.SSID(i);
    if (!name.length()) continue;
    // one entry per name (a network can have several access points)
    bool seen = false;
    for (int j = 0; j < i && !seen; j++) seen = WiFi.SSID(j) == name;
    if (seen) continue;
    if (listed++) out += ',';
    out += "{\"ssid\":";
    jsonString(out, name.c_str());
    out += ",\"rssi\":" + String(WiFi.RSSI(i));
    out += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? ",\"open\":true}" : ",\"open\":false}";
  }
  out += "]}";
  WiFi.scanDelete();
  server.send(200, "application/json", out);
}

void networkStart()
{
  loadWifi(wifiConfig);
  const char *ssid = joinSsid(wifiConfig);
  WiFi.setHostname(HOSTNAME);
  bool connected = false;
  if (ssid[0])
  {
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, joinPassword(wifiConfig));
    Serial.printf("joining %s", ssid);
    // the picture keeps running while this waits
    for (int i = 0; i < 150 && WiFi.status() != WL_CONNECTED; i++)
    {
      delay(100);
      if (i % 10 == 0) Serial.print('.');
    }
    connected = WiFi.status() == WL_CONNECTED;
    Serial.println(connected ? " connected" : " failed, starting access point");
  }
  if (connected)
  {
    snprintf(joinedSsid, sizeof(joinedSsid), "%s", ssid);
    configTzTime(settings.timezone, "pool.ntp.org", "time.google.com");
  }
  else
  {
    WiFi.disconnect(true);
    // station mode stays on next to the access point so the page can scan for networks
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(apSsid(wifiConfig), apPassword(wifiConfig));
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
  server.on("/api/time", HTTP_POST, handleTime);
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
  server.on("/api/wifi", HTTP_GET, handleWifiGet);
  server.on("/api/wifi", HTTP_POST, handleWifiSet);
  server.on("/api/wifi/forget", HTTP_POST, handleWifiForget);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/reboot", HTTP_POST, []() {
    if (!authorized()) return;
    server.send(200, "application/json", "{}");
    requestPower(POWER_REBOOT);
  });
  server.on("/api/shutdown", HTTP_POST, []() {
    if (!authorized()) return;
    server.send(200, "application/json", "{}");
    requestPower(POWER_SHUTDOWN);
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

void networkStop()
{
  server.stop();
  WiFi.mode(WIFI_OFF);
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
void networkStop() {}
void networkForget() {}
void networkStatus(char *buf, size_t n) { snprintf(buf, n, "WIFI OFF"); }

#endif
