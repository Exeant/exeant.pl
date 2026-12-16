#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <WiFiManager.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <math.h>
static constexpr int OLED_SDA=5, OLED_SCL=6, BOOT_BUTTON_PIN=9;
static constexpr uint32_t FETCH_INTERVAL_MS=5000, PAGE_INTERVAL_MS=4000;
static constexpr uint8_t PAGE_COUNT=4;
U8G2_SSD1306_72X40_ER_F_HW_I2C display(U8G2_R0,U8X8_PIN_NONE,OLED_SCL,OLED_SDA);
struct MinerData{const char* label;const char* ip;bool online=false;float hash10m=0,asicTemp=NAN,vrmTemp=NAN,powerW=NAN;};
MinerData miners[2]={{"GAMMA 602","192.168.1.119"},{"LUCKYAXE B101","192.168.1.160"}};
uint32_t lastFetch=0,lastPageChange=0,pressStart=0;bool buttonWasDown=false,longPressHandled=false,autoPages=true;uint8_t page=0;
float num(JsonVariantConst v,float fallback=NAN){if(v.is<bool>()||v.isNull())return fallback;if(v.is<float>()||v.is<double>()||v.is<int>()||v.is<long>()){float n=v.as<float>();return isfinite(n)?n:fallback;}return fallback;}
bool fetchMiner(MinerData&m){if(WiFi.status()!=WL_CONNECTED){m.online=false;return false;}WiFiClient client;HTTPClient http;String url=String("http://")+m.ip+"/api/system/info";http.setConnectTimeout(1200);http.setTimeout(1800);http.useHTTP10(true);if(!http.begin(client,url)){m.online=false;return false;}int code=http.GET();if(code!=HTTP_CODE_OK){http.end();m.online=false;return false;}JsonDocument doc;auto err=deserializeJson(doc,http.getStream());http.end();if(err){m.online=false;return false;}m.hash10m=num(doc["hashRate_10m"],num(doc["hashRate"],0));m.asicTemp=num(doc["temp"]);m.vrmTemp=num(doc["vrTemp"]);m.powerW=num(doc["power"]);m.online=true;return true;}
float totalHash(){float v=0;for(auto&m:miners)if(m.online)v+=m.hash10m;return v/1000.0f;}
float totalPower(){float v=0;for(auto&m:miners)if(m.online&&isfinite(m.powerW))v+=m.powerW;return v;}
uint8_t onlineCount(){return(miners[0].online?1:0)+(miners[1].online?1:0);}
void drawOverview(){char b[24];display.setFont(u8g2_font_5x7_tf);display.drawStr(0,7,"EXEANT MINER");snprintf(b,sizeof(b),"%u/2",onlineCount());display.drawStr(57,7,b);display.setFont(u8g2_font_7x13B_tf);snprintf(b,sizeof(b),"%.2f TH/s",totalHash());display.drawStr(0,23,b);display.setFont(u8g2_font_5x7_tf);snprintf(b,sizeof(b),"%.1fW TOTAL",totalPower());display.drawStr(0,37,b);}
void drawMiner(uint8_t i){auto&m=miners[i];char b[24];display.setFont(u8g2_font_5x7_tf);display.drawStr(0,7,i==0?"GAMMA 602":"LUCKYAXE B101");display.drawStr(57,7,m.online?"ON":"OFF");if(!m.online){display.setFont(u8g2_font_6x10_tf);display.drawStr(0,24,"NO DATA");return;}display.setFont(u8g2_font_7x13B_tf);snprintf(b,sizeof(b),"%.0f GH/s",m.hash10m);display.drawStr(0,23,b);display.setFont(u8g2_font_5x7_tf);if(isfinite(m.asicTemp)&&isfinite(m.powerW))snprintf(b,sizeof(b),"%.1fC %.1fW",m.asicTemp,m.powerW);else snprintf(b,sizeof(b),"ASIC %.1fC",m.asicTemp);display.drawStr(0,37,b);}
void drawNetwork(){char b[24];display.setFont(u8g2_font_5x7_tf);display.drawStr(0,7,"NETWORK STATUS");if(WiFi.status()==WL_CONNECTED){snprintf(b,sizeof(b),"WIFI %ddBm",WiFi.RSSI());display.drawStr(0,20,b);snprintf(b,sizeof(b),"MINERS %u/2",onlineCount());display.drawStr(0,32,b);}else{display.drawStr(0,20,"WIFI OFFLINE");display.drawStr(0,32,"CHECK ROUTER");}}
void drawScreen(){display.clearBuffer();switch(page){case 0:drawOverview();break;case 1:drawMiner(0);break;case 2:drawMiner(1);break;default:drawNetwork();}display.sendBuffer();}
void handleButton(){bool down=digitalRead(BOOT_BUTTON_PIN)==LOW;uint32_t now=millis();if(down&&!buttonWasDown){pressStart=now;longPressHandled=false;}if(down&&!longPressHandled&&now-pressStart>=900){autoPages=!autoPages;longPressHandled=true;lastPageChange=now;drawScreen();}if(!down&&buttonWasDown&&!longPressHandled&&now-pressStart>35){page=(page+1)%PAGE_COUNT;autoPages=false;lastPageChange=now;drawScreen();}buttonWasDown=down;}
void message(const char*a,const char*b){display.clearBuffer();display.setFont(u8g2_font_5x7_tf);display.drawStr(0,12,a);display.drawStr(0,26,b);display.sendBuffer();}
void setup(){pinMode(BOOT_BUTTON_PIN,INPUT_PULLUP);Serial.begin(115200);Wire.begin(OLED_SDA,OLED_SCL);display.begin();display.setContrast(220);message("EXEANT MINER","STARTING...");WiFi.mode(WIFI_STA);WiFi.setSleep(false);WiFiManager wm;wm.setConfigPortalTimeout(180);wm.setConnectTimeout(20);if(!wm.autoConnect("EXEANT-MINER")){message("WIFI SETUP","RESTART DEVICE");delay(2500);ESP.restart();}message("WIFI CONNECTED","READING MINERS");fetchMiner(miners[0]);fetchMiner(miners[1]);lastFetch=millis();lastPageChange=millis();drawScreen();}
void loop(){uint32_t now=millis();handleButton();if(now-lastFetch>=FETCH_INTERVAL_MS){fetchMiner(miners[0]);fetchMiner(miners[1]);lastFetch=now;drawScreen();}if(autoPages&&now-lastPageChange>=PAGE_INTERVAL_MS){page=(page+1)%PAGE_COUNT;lastPageChange=now;drawScreen();}delay(15);}
