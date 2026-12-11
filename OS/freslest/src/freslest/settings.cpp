#include "settings.h"
#include "coreboost.h"
#include <LittleFS.h>
#include <Preferences.h>

Theme darkT  { 0x08a4, 0x2167, 0xffff, 0x9d78, 0x7e9f, 0x32cd };
Theme lightT { 0xFFFF, 0xCE59, 0x0000, 0x7BEF, 0x03EF, 0xE71C };

bool darkMode = true;
int  brightnessUI = 200;

extern bool soundEnabled;
int soundVolume = 180;

bool wifiEnabled = false;
bool btEnabled   = false;
bool nesFullscreen=false;

String wifiSSID = "";
String wifiPASS = "";

static Preferences prefs;
static constexpr const char* PREF_NS = "freslest";

Theme& TH() { return darkMode ? darkT : lightT; }

void settingsLoad() {
  prefs.begin(PREF_NS, true);
  boost::setMode(boost::decode(prefs.getUChar("cb_mode",uint8_t(boost::Mode::Automatic))));
  boost::enableProfile(prefs.getUChar("cb_on",1)!=0);
  darkMode     = prefs.getBool("dark", darkMode);
  brightnessUI = prefs.getInt("blui", brightnessUI);
  wifiEnabled  = prefs.getBool("wifi", wifiEnabled);
  btEnabled    = prefs.getBool("bt", btEnabled);
  nesFullscreen=prefs.getBool("nes_full",false);
  soundEnabled = prefs.getBool("snd", soundEnabled);
  soundVolume  = prefs.getInt("vol", soundVolume);
  wifiSSID     = prefs.getString("ssid", wifiSSID);
  wifiPASS     = prefs.getString("pass", wifiPASS);
  prefs.end();
}

bool settingsSetBoostEnabled(bool value){
  if(value==boost::enabledProfile())return true;
  if(!prefs.begin(PREF_NS,false))return false;
  bool saved=prefs.putUChar("cb_on",value)==1;
  prefs.end();if(saved)boost::enableProfile(value);
  return saved;
}

bool settingsSetBoostMode(uint8_t raw) {
  const auto mode=boost::decode(raw);
  if(mode==boost::selected())return true;
  if(!prefs.begin(PREF_NS,false))return false;
  const bool saved=prefs.putUChar("cb_mode",uint8_t(mode))==1;
  prefs.end();
  if(saved)boost::setMode(mode);
  return saved;
}

void settingsSave() {
  prefs.begin(PREF_NS, false);
  prefs.putBool("dark", darkMode);
  prefs.putInt("blui", brightnessUI);
  prefs.putBool("wifi", wifiEnabled);
  prefs.putBool("bt", btEnabled);
  prefs.putBool("nes_full",nesFullscreen);
  prefs.putBool("snd", soundEnabled);
  prefs.putInt("vol", soundVolume);
  prefs.putString("ssid", wifiSSID);
  prefs.putString("pass", wifiPASS);
  prefs.end();
}

void settingsSetWifiCreds(const String& ssid, const String& pass) {
  wifiSSID = ssid;
  wifiPASS = pass;
  wifiEnabled = (wifiSSID.length() > 0);
  settingsSave();
}

bool settingsSaveWifiForSetup(const char *ssid,const char *password){
  if(!prefs.begin(PREF_NS,false))return false;
  const bool saved=prefs.putString("ssid",ssid)==strlen(ssid) &&
                   prefs.putString("pass",password)==strlen(password) &&
                   prefs.getString("ssid")==ssid && prefs.getString("pass")==password &&
                   prefs.getString("pass") == password &&
                   prefs.putBool("wifi",true)==1;
  prefs.end();
  if(saved){wifiSSID=ssid;wifiPASS=password;wifiEnabled=true;}
  return saved;
}
