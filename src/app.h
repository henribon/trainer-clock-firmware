#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

#define FW_VERSION "1.2.0"
#define MAX_TASKS 24
#define MAX_TEAM 6
#define MAX_MONS 24
#define BL_PIN 5

struct Config {
  String ssid, pass, token, dsId, actDs, city;
  float lat = -23.55f, lon = -46.63f;
  uint8_t bright = 80;     // 0..100
  bool blInvert = true;    // luz de fundo ligada em nível baixo
  bool purple = false;     // cor de destaque roxa em vez de verde
};

struct Task { uint32_t h; char name[56]; bool urgent; };
struct Mon { char id[16]; char type[4]; uint16_t lv; uint16_t xp; };
struct Activity { char id[40]; char tipo[24]; int minutes; };
struct Weather {
  bool ok = false; float temp = 0; int code = -1; bool isDay = true;
  float tMax0 = 0, tMin0 = 0; int rain0 = 0; float tMax1 = 0; int rain1 = 0;
};

extern Config cfg;
extern Task tasks[MAX_TASKS];
extern int taskCount;
extern bool tasksOk;
extern Mon mons[MAX_MONS];
extern int monCount;
extern char team[MAX_TEAM][16];
extern int teamCount;
extern Weather wx;
extern TFT_eSPI tft;
extern bool apMode;

// store.cpp
void storeInit();
void loadConfig();
bool saveConfig();
void loadMons();
bool saveMons();
bool saveTeam();
Mon* findMon(const char* id);
bool addMon(const char* id, const char* type);
bool removeMon(const char* id);
int loadPrevIds(uint32_t* out, int max);
void savePrevIds(const uint32_t* ids, int n);
void installDefaultMons();
String monPath(const char* id);

// net.cpp
bool fetchTasks(int* completedOut);
bool fetchWeather();
int fetchActivities(Activity* out, int max);   // -1 = erro
bool markActivity(const char* id, int xp);
bool createActivity(const char* tipo, int minutes, int xp);

// game.cpp
int needXp(int lv);
bool awardMon(Mon* m, int xp);
int awardTeam(int xp);  // devolve quantos subiram de nível
const char* currentMonId(int hour);
bool weatherMatches(const char* type, int hour);
const char* typeLabel(const char* type);
bool validActivity(const char* tipo);
int activityXp(int minutes);
int awardActivity(const char* tipo, int minutes, int* xpOut);  // devolve quantos subiram de nível

// ui.cpp
void uiInit();
void uiSetBacklight();
void uiMessage(const String& l1, const String& l2, const String& l3);
void uiDrawAll();
void uiLoop();
void uiToast(const String& msg);
void uiReloadGif();
void uiPauseGif();
String asciiUpper(const String& s);

// web.cpp
void webInit();
void webLoop();
