// Переход со стандартной таблицы разделов (default.csv: 2 × 1.25 МБ под прошивку, 1.4 МБ LittleFS)
// на min_spiffs.csv (2 × 1.875 МБ, 128 КБ LittleFS) по сети, без USB — вкладка «Инфо».
//
// Как это работает:
//  1. настройки (mydata) копируются в NVS — NVS в обеих таблицах на одном месте;
//  2. стирается область будущей LittleFS (0x3D0000, 128 КБ) — там лежат блоки старой LittleFS;
//  3. перезаписывается сектор таблицы разделов 0x8000 (ESP-IDF запрещает это обычным путём,
//     поэтому на время записи у драйвера флеша снимается проверка region_protected);
//  4. перезагрузка: прошивка работает из app0 (0x10000) — в новой таблице app0 начинается там же,
//     otadata не меняется, LittleFS форматируется, настройки возвращаются из NVS.
// Опасный момент — шаг 3 (доли секунды): если в это время пропадёт питание, таблица останется
// стёртой и часы не загрузятся, пока их не прошить по USB.

#include <esp_flash.h>
#include <esp_partition.h>
#include <esp_ota_ops.h>
#include <Preferences.h>

#define REPART_TABLE_ADDR 0x8000
#define REPART_FS_ADDR    0x3D0000   // LittleFS в min_spiffs.csv
#define REPART_FS_SIZE    0x20000

// partitions.bin для min_spiffs.csv (6 разделов + MD5), остаток сектора — 0xFF
static const uint8_t MIN_SPIFFS_TABLE[224] = {
  0xaa, 0x50, 0x01, 0x02, 0x00, 0x90, 0x00, 0x00, 0x00, 0x50, 0x00, 0x00, 0x6e, 0x76, 0x73, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x50, 0x01, 0x00, 0x00, 0xe0, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x6f, 0x74, 0x61, 0x64,
  0x61, 0x74, 0x61, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x50, 0x00, 0x10, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x61, 0x70, 0x70, 0x30,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x50, 0x00, 0x11, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x61, 0x70, 0x70, 0x31,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x50, 0x01, 0x82, 0x00, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x02, 0x00, 0x73, 0x70, 0x69, 0x66,
  0x66, 0x73, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x50, 0x01, 0x03, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x01, 0x00, 0x63, 0x6f, 0x72, 0x65,
  0x64, 0x75, 0x6d, 0x70, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xeb, 0xeb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
  0xb4, 0x35, 0x13, 0xb1, 0x22, 0xc4, 0x18, 0x73, 0xa9, 0x01, 0x0b, 0x82, 0xec, 0x3a, 0x25, 0xbd
};

volatile bool repart_request = false;
uint32_t repart_armed_ms = 0;   // первая кнопка нажата — ждём подтверждения

const char* repartLayoutName() {
  const esp_partition_t* a0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
  if (!a0) return "unknown";
  if (a0->size == 0x140000) return "default (2 x 1280K app, 1408K LittleFS)";
  if (a0->size == 0x1E0000) return "min_spiffs (2 x 1920K app, 128K LittleFS)";
  return "custom";
}

// Можно ли переразметить: таблица ровно стандартная и прошивка работает из app0
bool repartEligible(const char*& why) {
  const esp_partition_t* run = esp_ota_get_running_partition();
  const esp_partition_t* a0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
  const esp_partition_t* a1 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
  const esp_partition_t* fs = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, NULL);
  const esp_partition_t* nvs = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, NULL);
  if (!run || !a0 || !a1 || !fs || !nvs) { why = "unknown partition table"; return false; }
  if (a0->size == 0x1E0000) { why = "already min_spiffs"; return false; }
  if (!(a0->address == 0x10000 && a0->size == 0x140000 && a1->address == 0x150000 && a1->size == 0x140000
        && fs->address == 0x290000 && fs->size == 0x160000 && nvs->address == 0x9000 && nvs->size == 0x5000)) {
    why = "non-standard partition table"; return false;
  }
  if (run->address != 0x10000) { why = "firmware runs from app1: update it once more by OTA, then retry"; return false; }
  if (ESP.getFlashChipSize() < 0x400000) { why = "flash smaller than 4 MB"; return false; }
  why = "";
  return true;
}

// Запись/стирание в обход проверки защищённых областей (только на время вызова)
static esp_flash_os_functions_t repartOsFunc;
static esp_err_t repartFlash(bool erase, uint32_t addr, const void* src, uint32_t len) {
  esp_flash_t* chip = esp_flash_default_chip;
  const esp_flash_os_functions_t* saved = chip->os_func;
  repartOsFunc = *saved;
  repartOsFunc.region_protected = NULL;
  chip->os_func = &repartOsFunc;
  esp_err_t e = erase ? esp_flash_erase_region(chip, addr, len) : esp_flash_write(chip, src, addr, len);
  chip->os_func = saved;
  return e;
}

static bool repartWriteSector(const uint8_t* sec, uint8_t* chk) {
  if (repartFlash(true, REPART_TABLE_ADDR, NULL, 0x1000) != ESP_OK) return false;
  if (repartFlash(false, REPART_TABLE_ADDR, sec, 0x1000) != ESP_OK) return false;
  if (esp_flash_read(esp_flash_default_chip, chk, REPART_TABLE_ADDR, 0x1000) != ESP_OK) return false;
  return memcmp(sec, chk, 0x1000) == 0;
}

void repartRun() {
  const char* why;
  if (!repartEligible(why)) { log_add('W', "Repartition refused: %s", why); return; }
  uint8_t* oldS = (uint8_t*)heap_caps_malloc(0x1000, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  uint8_t* newS = (uint8_t*)heap_caps_malloc(0x1000, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  uint8_t* chk  = (uint8_t*)heap_caps_malloc(0x1000, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!oldS || !newS || !chk) { log_add('W', "Repartition: no memory"); free(oldS); free(newS); free(chk); return; }
  bool ok = esp_flash_read(esp_flash_default_chip, oldS, REPART_TABLE_ADDR, 0x1000) == ESP_OK
            && oldS[0] == 0xAA && oldS[1] == 0x50;
  if (!ok) { log_add('W', "Repartition: cannot read current table"); free(oldS); free(newS); free(chk); return; }
  // загрузчик должен понимать запись MD5 (0xEBEB): она есть и в текущей таблице — значит понимает
  bool md5 = false;
  for (int off = 0; off < 0xC00; off += 32) if (oldS[off] == 0xEB && oldS[off + 1] == 0xEB) { md5 = true; break; }
  if (!md5) { log_add('W', "Repartition refused: current table has no MD5 entry (old bootloader)"); free(oldS); free(newS); free(chk); return; }
  memset(newS, 0xFF, 0x1000);
  memcpy(newS, MIN_SPIFFS_TABLE, sizeof(MIN_SPIFFS_TABLE));

  // 1. настройки -> NVS
  Preferences p;
  size_t n = 0;
  if (p.begin("repart", false)) {
    n = p.putBytes("cfg", &mydata, sizeof(mydata));
    p.end();
  }
  if (n != sizeof(mydata)) { log_add('W', "Repartition: settings backup to NVS failed"); free(oldS); free(newS); free(chk); return; }
  log_add('I', "Repartition: settings saved to NVS, writing new table");
  Serial.flush();

  // 2. область будущей LittleFS — пустая (LittleFS отформатируется при загрузке)
  LittleFS.end();
  if (repartFlash(true, REPART_FS_ADDR, NULL, REPART_FS_SIZE) != ESP_OK) {
    log_add('W', "Repartition: erase of new LittleFS area failed, table not changed");
    LittleFS.begin(FORMAT_LITTLEFS_IF_FAILED);
    free(oldS); free(newS); free(chk);
    return;
  }

  // 3. таблица разделов
  if (!repartWriteSector(newS, chk)) {
    bool back = repartWriteSector(oldS, chk) || repartWriteSector(oldS, chk);
    log_add('W', "Repartition: table write failed, old table %s", back ? "restored" : "NOT restored");
    LittleFS.begin(FORMAT_LITTLEFS_IF_FAILED);
    free(oldS); free(newS); free(chk);
    return;
  }
  free(oldS); free(newS); free(chk);
  log_add('I', "Repartition: new table written, restarting");
  Serial.flush();
  delay(200);
  ESP.restart();
}

// При загрузке: настройки, сохранённые перед переразметкой, возвращаются в /setting.dat
bool repartRestoreSettings() {
  Preferences p;
  if (!p.begin("repart", false)) return false;
  size_t n = p.getBytesLength("cfg");
  bool restored = false;
  if (n == sizeof(mydata)) restored = p.getBytes("cfg", &mydata, n) == n;
  if (n) p.clear();
  p.end();
  if (restored) {
    fd.updateNow();
    log_add('I', "Settings restored from NVS after repartition (%s)", repartLayoutName());
  } else if (n) {
    log_add('W', "Repartition settings backup has wrong size %u, ignored", (unsigned)n);
  }
  return restored;
}
