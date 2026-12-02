// Diagnóstico de reinícios: a cada etapa importante, o relógio anota na memória RTC (que
// sobrevive a reinício por exceção, watchdog ou software) o que estava fazendo e quanta memória
// havia. No boot seguinte, junta isso ao motivo do reinício e guarda os 8 últimos em /boots.bin.
#include "app.h"
#include <user_interface.h>

static const uint32_t MAGIC = 0xC1CADA02;
static const char* BOOTS_FILE = "/boots.bin";

// Escrita na RTC é em blocos de 4 bytes: 16 bytes, sem enchimento escondido.
struct Crumb { uint32_t magic; uint8_t stage; uint8_t pad; uint16_t heapMin, blockMin; uint16_t pad2; uint32_t upSec; };

static Crumb cr;
static bool crInit = false;

static uint16_t clamp16(uint32_t v) { return v > 65535 ? 65535 : (uint16_t)v; }

void diagStage(uint8_t s) {
  if (!crInit) {
    memset(&cr, 0, sizeof(cr));
    cr.magic = MAGIC;
    cr.heapMin = cr.blockMin = 0xFFFF;
    crInit = true;
  }
  cr.stage = s;
  uint16_t h = clamp16(ESP.getFreeHeap()), b = clamp16(ESP.getMaxFreeBlockSize());
  if (h < cr.heapMin) cr.heapMin = h;
  if (b < cr.blockMin) cr.blockMin = b;
  cr.upSec = millis() / 1000;
  ESP.rtcUserMemoryWrite(0, (uint32_t*)&cr, sizeof(cr));
}

uint8_t diagGetStage() { return crInit ? cr.stage : 0; }

void diagIdle() {
  if (crInit && cr.stage) diagStage(0);
}

bool diagLoadBoots(BootLog& l) {
  if (loadBlob(BOOTS_FILE, 1, &l, sizeof(l)) && l.n <= BOOT_LOG) return true;
  memset(&l, 0, sizeof(l));
  return false;
}

void diagBoot() {
  Crumb old;
  bool ok = ESP.rtcUserMemoryRead(0, (uint32_t*)&old, sizeof(old)) && old.magic == MAGIC;
  rst_info* ri = ESP.getResetInfoPtr();
  BootRec r;
  memset(&r, 0, sizeof(r));
  r.reason = ri ? (uint8_t)ri->reason : 255;
  r.exccause = ri ? (uint8_t)ri->exccause : 0;
  r.epc1 = ri ? ri->epc1 : 0;
  r.valid = ok;
  r.stage = ok ? old.stage : 255;
  r.heapMin = ok ? old.heapMin : 0;
  r.blockMin = ok ? old.blockMin : 0;
  r.upSec = ok ? old.upSec : 0;
  BootLog log;
  diagLoadBoots(log);
  if (log.n == BOOT_LOG) { memmove(&log.r[0], &log.r[1], (BOOT_LOG - 1) * sizeof(BootRec)); log.n--; }
  log.r[log.n++] = r;
  saveBlob(BOOTS_FILE, 1, &log, sizeof(log));
  Serial.printf_P(PSTR("[diag] reinicio anterior: motivo %u exc %u epc1 %08x etapa %u heapMin %u blocoMin %u up %us\n"),
                  r.reason, r.exccause, (unsigned)r.epc1, r.stage, r.heapMin, r.blockMin, (unsigned)r.upSec);
  crInit = false;
  diagStage(0);  // migalha nova para este boot
}
