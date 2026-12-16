#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <WiFiManager.h>
#include <ArduinoOTA.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <math.h>

static constexpr int OLED_SDA=5, OLED_SCL=6, BOOT_BUTTON_PIN=9;
static constexpr uint8_t PAGE_COUNT=5;
U8G2_SSD1306_72X40_ER_F_HW_I2C display(U8G2_R0,U8X8_PIN_NONE,OLED_SCL,OLED_SDA);
WebServer server(80);
Preferences prefs;

struct Settings {
  char name[2][24];
  char ip[2][16];
  uint16_t refreshSec=5;
  uint16_t pageSec=4;
  uint8_t contrast=220;
  bool autoPages=true;
} cfg;
struct MinerData { bool online=false; float hash10m=0,asicTemp=NAN,vrmTemp=NAN,powerW=NAN; uint32_t lastOk=0; };
MinerData miners[2];
uint32_t lastFetch=0,lastPageChange=0,pressStart=0;
bool buttonWasDown=false,longPressHandled=false;
uint8_t page=0;

const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html><html lang="pl"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#071426"><title>EXEANT Miner Monitor</title>
<style>
:root{color-scheme:dark;--bg:#071426;--panel:#10243d;--line:#203b5c;--muted:#91a9c5;--blue:#42a5ff;--cyan:#51d5e8;--green:#42d392;--red:#ff667a}
*{box-sizing:border-box}body{margin:0;background:radial-gradient(ellipse at 20% 0,#17395c 0,transparent 42%),var(--bg);color:#edf5ff;font:15px system-ui,Segoe UI,sans-serif}
main{max-width:1080px;margin:auto;padding:24px}.top{display:flex;justify-content:space-between;align-items:center;gap:12px;margin-bottom:22px}.brand{font-weight:800;letter-spacing:1.5px}.brand span{color:var(--cyan)}.status{font-size:12px;color:var(--green);border:1px solid #28634f;padding:6px 10px;border-radius:20px}
h1{font-size:clamp(25px,5vw,38px);margin:8px 0}.sub{color:var(--muted);margin:0 0 22px}.grid{display:grid;grid-template-columns:repeat(4,1fr);gap:12px}.card{background:linear-gradient(145deg,#132c49,#0d1d32);border:1px solid var(--line);border-radius:16px;padding:18px;box-shadow:0 12px 30px #0002}.metric small,.muted{color:var(--muted)}.metric strong{display:block;font-size:clamp(24px,4vw,34px);margin-top:7px;letter-spacing:-1px}.unit{font-size:13px;color:var(--muted)}.miners{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-top:12px}.miner-head{display:flex;justify-content:space-between;gap:10px;align-items:center}.pill{font-size:11px;padding:4px 8px;border-radius:20px;background:#1a493c;color:var(--green)}.pill.off{background:#4b2631;color:#ff9baa}.stats{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-top:18px}.stats b{display:block;font-size:19px;margin-top:4px}.section{margin-top:26px}.section h2{font-size:18px}.formgrid{display:grid;grid-template-columns:repeat(2,1fr);gap:14px}.field label{display:block;color:var(--muted);font-size:12px;margin-bottom:6px}.field input,.field select{width:100%;background:#08182b;color:#fff;border:1px solid #2b4969;border-radius:9px;padding:11px;font:inherit}.actions{display:flex;gap:10px;align-items:center;margin-top:18px;flex-wrap:wrap}button{background:linear-gradient(90deg,#1685e5,#27b4d0);border:0;border-radius:10px;color:white;font-weight:700;padding:12px 18px;cursor:pointer}button.secondary{background:#203b5c}.note{font-size:12px;color:var(--muted)}footer{margin:26px 0;color:#7189a5;font-size:12px}
@media(max-width:760px){main{padding:16px}.grid{grid-template-columns:repeat(2,1fr)}.miners{grid-template-columns:1fr}.formgrid{grid-template-columns:1fr}.stats{gap:6px}.card{padding:14px}}
</style></head><body><main>
<div class="top"><div class="brand">EXEANT <span>/ MINER MONITOR</span></div><div class="status" id="global">CONNECTING</div></div>
<h1>Mining overview</h1><p class="sub">Lokalny panel monitoringu koparek AxeOS</p>
<div class="grid">
<div class="card metric"><small>ŁĄCZNY HASHRATE</small><strong id="hash">—</strong><span class="unit">10 min average</span></div>
<div class="card metric"><small>POBÓR MOCY</small><strong id="power">—</strong><span class="unit">W całego zestawu</span></div>
<div class="card metric"><small>AKTYWNE KOPARKI</small><strong id="online">—</strong><span class="unit">połączenie HTTP</span></div>
<div class="card metric"><small>WI-FI</small><strong id="rssi">—</strong><span class="unit">RSSI</span></div>
</div>
<div class="miners" id="miners"></div>
<div class="section"><h2>Ustawienia urządzenia</h2><div class="card">
<div class="formgrid">
<div class="field"><label>Nazwa koparki 1</label><input id="n0" maxlength="23"></div><div class="field"><label>Adres IP koparki 1</label><input id="ip0" maxlength="15"></div>
<div class="field"><label>Nazwa koparki 2</label><input id="n1" maxlength="23"></div><div class="field"><label>Adres IP koparki 2</label><input id="ip1" maxlength="15"></div>
<div class="field"><label>Odświeżanie danych (sekundy)</label><input id="refresh" type="number" min="2" max="60"></div><div class="field"><label>Zmiana ekranu OLED (sekundy)</label><input id="page" type="number" min="2" max="30"></div>
<div class="field"><label>Kontrast OLED</label><input id="contrast" type="number" min="20" max="255"></div><div class="field"><label>Automatyczna zmiana ekranów</label><select id="auto"><option value="true">Włączona</option><option value="false">Wyłączona</option></select></div>
</div><div class="actions"><button onclick="save()">ZAPISZ USTAWIENIA</button><button class="secondary" onclick="loadConfig()">ODŚWIEŻ KONFIGURACJĘ</button><span class="note" id="msg">Zmiany są zapisywane w pamięci ESP32.</span></div>
</div></div>
<div class="section"><h2>Sieć Wi-Fi</h2><div class="card"><p class="muted">Po zmianie routera lub hasła uruchom ponowną konfigurację Wi-Fi. ESP32 wystawi sieć konfiguracyjną EXEANT-MINER.</p><button class="secondary" onclick="wifiReset()">KONFIGURUJ WI-FI</button></div></div>
<footer>EXEANT Miner Monitor · Dane odświeżane lokalnie z urządzeń AxeOS</footer></main>
<script>
const $=id=>document.getElementById(id);let busy=false;
async function refresh(){if(busy)return;try{let r=await fetch('/api/status',{cache:'no-store'});let d=await r.json();$('global').textContent=d.online+'/2 MINERS ONLINE';$('hash').textContent=d.hash.toFixed(2)+' TH/s';$('power').textContent=d.power.toFixed(1)+' W';$('online').textContent=d.online+'/2';$('rssi').textContent=d.rssi+' dBm';$('miners').innerHTML=d.miners.map(m=>'<div class="card"><div class="miner-head"><b>'+esc(m.name)+'</b><span class="pill '+(m.online?'':'off')+'">'+(m.online?'ONLINE':'OFFLINE')+'</span></div><div class="metric"><strong>'+ (m.online?(m.hash/1000).toFixed(2)+' TH/s':'—')+'</strong></div><div class="stats"><div><small>ASIC</small><b>'+(m.online?m.asic.toFixed(1)+'°C':'—')+'</b></div><div><small>VRM</small><b>'+(m.online?m.vrm.toFixed(1)+'°C':'—')+'</b></div><div><small>MOC</small><b>'+(m.online?m.power.toFixed(1)+' W':'—')+'</b></div></div></div>').join('');}catch(e){$('global').textContent='ESP32 OFFLINE'}}
function esc(s){return String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
async function loadConfig(){try{let r=await fetch('/api/config');let c=await r.json();$('n0').value=c.name[0];$('ip0').value=c.ip[0];$('n1').value=c.name[1];$('ip1').value=c.ip[1];$('refresh').value=c.refresh;$('page').value=c.page;$('contrast').value=c.contrast;$('auto').value=String(c.auto)}catch(e){$('msg').textContent='Nie udało się pobrać konfiguracji'}}
async function save(){busy=true;$('msg').textContent='Zapisywanie…';try{let body={name:[$('n0').value,$('n1').value],ip:[$('ip0').value,$('ip1').value],refresh:+$('refresh').value,page:+$('page').value,contrast:+$('contrast').value,auto:$('auto').value==='true'};let r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});let d=await r.json();$('msg').textContent=d.ok?'Zapisano. Ustawienia aktywne.':'Błąd: '+d.error;refresh()}catch(e){$('msg').textContent='Błąd zapisu'}finally{busy=false}}
async function wifiReset(){if(!confirm('Uruchomić konfigurację Wi-Fi?'))return;await fetch('/api/wifi-reset',{method:'POST'});$('msg').textContent='ESP32 uruchamia portal Wi-Fi EXEANT-MINER.'}
loadConfig();refresh();setInterval(refresh,3000);
</script></body></html>
)HTML";

void defaults(){strlcpy(cfg.name[0],"BITAXE GAMMA 602",sizeof(cfg.name[0]));strlcpy(cfg.name[1],"LUCKYAXE B101",sizeof(cfg.name[1]));strlcpy(cfg.ip[0],"192.168.1.119",sizeof(cfg.ip[0]));strlcpy(cfg.ip[1],"192.168.1.160",sizeof(cfg.ip[1]));cfg.refreshSec=5;cfg.pageSec=4;cfg.contrast=220;cfg.autoPages=true;}
void loadSettings(){defaults();prefs.begin("exeant",true);for(int i=0;i<2;i++){String nk="name"+String(i),ik="ip"+String(i);prefs.getString(nk.c_str(),cfg.name[i],sizeof(cfg.name[i]));prefs.getString(ik.c_str(),cfg.ip[i],sizeof(cfg.ip[i]));}cfg.refreshSec=prefs.getUShort("refresh",cfg.refreshSec);cfg.pageSec=prefs.getUShort("page",cfg.pageSec);cfg.contrast=prefs.getUChar("contrast",cfg.contrast);cfg.autoPages=prefs.getBool("auto",cfg.autoPages);prefs.end();}
void saveSettings(){prefs.begin("exeant",false);for(int i=0;i<2;i++){String nk="name"+String(i),ik="ip"+String(i);prefs.putString(nk.c_str(),cfg.name[i]);prefs.putString(ik.c_str(),cfg.ip[i]);}prefs.putUShort("refresh",cfg.refreshSec);prefs.putUShort("page",cfg.pageSec);prefs.putUChar("contrast",cfg.contrast);prefs.putBool("auto",cfg.autoPages);prefs.end();}
float num(JsonVariantConst v,float fallback=NAN){if(v.is<bool>()||v.isNull())return fallback;if(v.is<float>()||v.is<double>()||v.is<int>()||v.is<long>()){float n=v.as<float>();return isfinite(n)?n:fallback;}return fallback;}
bool fetchMiner(uint8_t i){MinerData &m=miners[i];if(WiFi.status()!=WL_CONNECTED){m.online=false;return false;}WiFiClient client;HTTPClient http;String url=String("http://")+cfg.ip[i]+"/api/system/info";http.setConnectTimeout(1200);http.setTimeout(1800);http.useHTTP10(true);if(!http.begin(client,url)){m.online=false;return false;}int code=http.GET();if(code!=HTTP_CODE_OK){http.end();m.online=false;return false;}JsonDocument doc;auto err=deserializeJson(doc,http.getStream());http.end();if(err){m.online=false;return false;}m.hash10m=num(doc["hashRate_10m"],num(doc["hashRate"],0));m.asicTemp=num(doc["temp"]);m.vrmTemp=num(doc["vrTemp"]);m.powerW=num(doc["power"]);m.online=true;m.lastOk=millis();return true;}
float totalHash(){float v=0;for(auto&m:miners)if(m.online)v+=m.hash10m;return v/1000.0f;}
float totalPower(){float v=0;for(auto&m:miners)if(m.online&&isfinite(m.powerW))v+=m.powerW;return v;}
uint8_t onlineCount(){return(miners[0].online?1:0)+(miners[1].online?1:0);}
void drawOverview(){char b[24];display.setFont(u8g2_font_5x7_tf);display.drawStr(0,7,"EXEANT MINER");snprintf(b,sizeof(b),"%u/2",onlineCount());display.drawStr(57,7,b);display.setFont(u8g2_font_7x13B_tf);snprintf(b,sizeof(b),"%.2f TH/s",totalHash());display.drawStr(0,23,b);display.setFont(u8g2_font_5x7_tf);snprintf(b,sizeof(b),"%.1fW TOTAL",totalPower());display.drawStr(0,37,b);}
void drawMiner(uint8_t i){auto&m=miners[i];char b[24];display.setFont(u8g2_font_5x7_tf);display.drawStr(0,7,cfg.name[i]);display.drawStr(57,7,m.online?"ON":"OFF");if(!m.online){display.setFont(u8g2_font_6x10_tf);display.drawStr(0,24,"NO DATA");return;}display.setFont(u8g2_font_7x13B_tf);snprintf(b,sizeof(b),"%.0f GH/s",m.hash10m);display.drawStr(0,23,b);display.setFont(u8g2_font_5x7_tf);if(isfinite(m.asicTemp)&&isfinite(m.powerW))snprintf(b,sizeof(b),"%.1fC %.1fW",m.asicTemp,m.powerW);else snprintf(b,sizeof(b),"ASIC %.1fC",m.asicTemp);display.drawStr(0,37,b);}
void drawNetwork(){char b[24];display.setFont(u8g2_font_5x7_tf);display.drawStr(0,7,"EXEANT / NETWORK");if(WiFi.status()==WL_CONNECTED){IPAddress a=WiFi.localIP();snprintf(b,sizeof(b),"IP %u.%u.%u.%u",a[0],a[1],a[2],a[3]);display.drawStr(0,19,b);snprintf(b,sizeof(b),"WIFI %ddBm  %u/2",WiFi.RSSI(),onlineCount());display.drawStr(0,32,b);}else{display.drawStr(0,19,"WIFI OFFLINE");display.drawStr(0,32,"CHECK ROUTER");}}
void drawEfficiency(){char b[24];display.setFont(u8g2_font_5x7_tf);display.drawStr(0,7,"ENERGY EFFICIENCY");float h=totalHash();float e=h>0?totalPower()/h:0;display.setFont(u8g2_font_7x13B_tf);snprintf(b,sizeof(b),"%.1f J/TH",e);display.drawStr(0,24,b);display.setFont(u8g2_font_5x7_tf);snprintf(b,sizeof(b),"%.1f W  %.2f TH",totalPower(),h);display.drawStr(0,37,b);}
void drawScreen(){display.clearBuffer();switch(page){case 0:drawOverview();break;case 1:drawMiner(0);break;case 2:drawMiner(1);break;case 3:drawNetwork();break;default:drawEfficiency();}display.sendBuffer();}
void handleButton(){bool down=digitalRead(BOOT_BUTTON_PIN)==LOW;uint32_t now=millis();if(down&&!buttonWasDown){pressStart=now;longPressHandled=false;}if(down&&!longPressHandled&&now-pressStart>=900){cfg.autoPages=!cfg.autoPages;lastPageChange=now;longPressHandled=true;drawScreen();}if(!down&&buttonWasDown&&!longPressHandled&&now-pressStart>35){page=(page+1)%PAGE_COUNT;cfg.autoPages=false;lastPageChange=now;drawScreen();}buttonWasDown=down;}
void handleStatus(){JsonDocument d;d["hash"]=totalHash();d["power"]=totalPower();d["online"]=onlineCount();d["rssi"]=WiFi.RSSI();JsonArray a=d["miners"].to<JsonArray>();for(int i=0;i<2;i++){JsonObject o=a.add<JsonObject>();o["name"]=cfg.name[i];o["online"]=miners[i].online;o["hash"]=miners[i].hash10m;o["asic"]=isfinite(miners[i].asicTemp)?miners[i].asicTemp:0;o["vrm"]=isfinite(miners[i].vrmTemp)?miners[i].vrmTemp:0;o["power"]=isfinite(miners[i].powerW)?miners[i].powerW:0;}String out;serializeJson(d,out);server.send(200,"application/json",out);}
void handleGetConfig(){JsonDocument d;JsonArray n=d["name"].to<JsonArray>(),ip=d["ip"].to<JsonArray>();for(int i=0;i<2;i++){n.add(cfg.name[i]);ip.add(cfg.ip[i]);}d["refresh"]=cfg.refreshSec;d["page"]=cfg.pageSec;d["contrast"]=cfg.contrast;d["auto"]=cfg.autoPages;String out;serializeJson(d,out);server.send(200,"application/json",out);}
bool validIp(const char*s){IPAddress ip;return ip.fromString(s);}
void handleSaveConfig(){JsonDocument d;auto err=deserializeJson(d,server.arg("plain"));if(err){server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid JSON\"}");return;}for(int i=0;i<2;i++){const char*n=d["name"][i]|"",*ip=d["ip"][i]|"";if(strlen(n)<1||strlen(n)>23||!validIp(ip)){server.send(400,"application/json","{\"ok\":false,\"error\":\"check miner name and IPv4 address\"}");return;}}int r=d["refresh"]|5,p=d["page"]|4,c=d["contrast"]|220;if(r<2||r>60||p<2||p>30||c<20||c>255){server.send(400,"application/json","{\"ok\":false,\"error\":\"value outside allowed range\"}");return;}for(int i=0;i<2;i++){strlcpy(cfg.name[i],d["name"][i],sizeof(cfg.name[i]));strlcpy(cfg.ip[i],d["ip"][i],sizeof(cfg.ip[i]));}cfg.refreshSec=r;cfg.pageSec=p;cfg.contrast=c;cfg.autoPages=d["auto"]|true;saveSettings();display.setContrast(cfg.contrast);lastFetch=0;lastPageChange=millis();server.send(200,"application/json","{\"ok\":true}");}
void handleWifiReset(){server.send(200,"application/json","{\"ok\":true}");delay(300);WiFiManager wm;wm.resetSettings();ESP.restart();}
void setupWeb(){server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",INDEX_HTML);});server.on("/api/status",HTTP_GET,handleStatus);server.on("/api/config",HTTP_GET,handleGetConfig);server.on("/api/config",HTTP_POST,handleSaveConfig);server.on("/api/wifi-reset",HTTP_POST,handleWifiReset);server.on("/api/restart",HTTP_POST,[]{server.send(200,"application/json","{\"ok\":true}");delay(250);ESP.restart();});server.onNotFound([]{server.send(404,"text/plain","Not found");});server.begin();}
void showBoot(const char* a,const char* b){display.clearBuffer();display.setFont(u8g2_font_5x7_tf);display.drawStr(0,12,a);display.drawStr(0,27,b);display.sendBuffer();}
void setup(){pinMode(BOOT_BUTTON_PIN,INPUT_PULLUP);Serial.begin(115200);delay(150);Wire.begin(OLED_SDA,OLED_SCL);display.begin();loadSettings();display.setContrast(cfg.contrast);showBoot("EXEANT MINER","STARTING WIFI");Serial.println("[EXEANT] boot");WiFi.mode(WIFI_STA);WiFi.setSleep(false);WiFi.setAutoReconnect(true);WiFiManager wm;wm.setConfigPortalTimeout(300);wm.setConnectTimeout(15);wm.setAPCallback([](WiFiManager*){showBoot("WIFI CONFIG MODE","JOIN EXEANT-MINER");Serial.println("[EXEANT] config portal active");});showBoot("CONNECTING WIFI","PLEASE WAIT...");Serial.println("[EXEANT] connecting / portal");bool connected=wm.autoConnect("EXEANT-MINER");if(!connected||WiFi.status()!=WL_CONNECTED){showBoot("WIFI NOT CONNECTED","RESTART / RETRY");Serial.println("[EXEANT] WiFi connection failed");delay(2500);ESP.restart();}Serial.print("[EXEANT] WiFi connected, IP: ");Serial.println(WiFi.localIP());showBoot("WIFI CONNECTED","STARTING WEB...");setupWeb();ArduinoOTA.setHostname("EXEANT-MINER");ArduinoOTA.begin();Serial.println("[EXEANT] HTTP server and OTA ready");page=3;lastFetch=0;lastPageChange=millis();drawScreen();}
void loop(){uint32_t now=millis();server.handleClient();ArduinoOTA.handle();handleButton();if(now-lastFetch>=(uint32_t)cfg.refreshSec*1000){fetchMiner(0);fetchMiner(1);lastFetch=now;drawScreen();}if(cfg.autoPages&&now-lastPageChange>=(uint32_t)cfg.pageSec*1000){page=(page+1)%PAGE_COUNT;lastPageChange=now;drawScreen();}delay(5);}
