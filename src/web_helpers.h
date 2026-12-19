// Веб-интерфейс: общие элементы страниц (компактные обёртки GyverPortal, строки уровней, таблица narodmon)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

#include <lang.h>
#include <repart.h>

// Экономия флеша: макросы GyverPortal разворачивают вызовы со строковыми аргументами по умолчанию
// в каждом месте страницы (~150 раз). Через отдельные не встраиваемые функции код страницы заметно меньше
__attribute__((noinline)) void boxBegin(GPalign a) { GP.BOX_BEGIN(a); }
__attribute__((noinline)) void boxEnd() { GP.BOX_END(); }
#undef M_BOX1
#undef M_BOX2
#define M_BOX1(args) boxBegin(GP_JUSTIFY); args; boxEnd();
#define M_BOX2(align, args) boxBegin(align); args; boxEnd();

// Те же элементы GyverPortal, но строки передаются как const char* (без временных String в каждом вызове)
__attribute__((noinline)) void gpLabel(const char* v) { GP.LABEL(v); }
__attribute__((noinline)) void gpLabel(const String& v) { GP.LABEL(v); }
__attribute__((noinline)) void gpLabel(const __FlashStringHelper* v) { GP.LABEL(String(v)); }
__attribute__((noinline)) void gpSwitch(const char* id, bool v, PGM_P st = GP_GREEN) { GP.SWITCH(id, v, st); }
__attribute__((noinline)) void gpCheck(const char* id, bool v, PGM_P st = GP_GREEN) { GP.CHECK(id, v, st); }
__attribute__((noinline)) void gpSpinner(const char* id, float v, float mn, float mx, float step, uint16_t dec, PGM_P st, const char* w, bool dis) { GP.SPINNER(id, v, mn, mx, step, dec, st, w, dis); }
__attribute__((noinline)) void gpSlider(const char* id, float v, float mn, float mx, float step, uint8_t dec, PGM_P st) { GP.SLIDER(id, v, mn, mx, step, dec, st); }
__attribute__((noinline)) void gpSelect(const char* id, const char* list, int sel, bool nums = 0, bool dis = 0, bool rel = 0) { GP.SELECT(id, list, sel, nums, dis, rel); }
__attribute__((noinline)) void gpSelect(const char* id, const String& list, int sel, bool nums = 0, bool dis = 0, bool rel = 0) { GP.SELECT(id, list, sel, nums, dis, rel); }
__attribute__((noinline)) void gpButtonMini(const char* id, const char* text, const char* tar = "", PGM_P st = GP_GREEN, const char* w = "", bool dis = 0, bool rel = 0) { GP.BUTTON_MINI(id, text, tar, st, w, dis, rel); }
__attribute__((noinline)) void gpButtonMini(const char* id, const String& text, const char* tar = "", PGM_P st = GP_GREEN, const char* w = "", bool dis = 0, bool rel = 0) { GP.BUTTON_MINI(id, text, tar, st, w, dis, rel); }
__attribute__((noinline)) void gpText(const char* id, const char* place, const char* value, const char* w, int maxlen = 0) { GP.TEXT(id, place, value, w, maxlen); }
__attribute__((noinline)) void gpText(const char* id, const char* place, const String& value, const char* w, int maxlen = 0) { GP.TEXT(id, place, value, w, maxlen); }

byte buzzerIntervalToIdx(byte interval) {
  if (interval == 10) return 1;
  if (interval == 30) return 2;
  if (interval == 60) return 3;
  return 0;
}

byte buzzerIdxToInterval(byte idx) {
  if (idx == 1) return 10;
  if (idx == 2) return 30;
  if (idx == 3) return 60;
  return 5;
}

// Строки уровней яркости «порог, лк — яркость, % — удалить» и кнопка добавления.
// Имена полей: <pLux>N, <pPct>N, <pRm>N, addId. У первого уровня порог всегда 0 (поле неактивно).
void levelRows(const char* pLux, const char* pPct, const char* pRm, const char* addId, const uint16_t* lux, const byte* pct, byte n)
{
  for (byte i = 0; i < n; i++) {
    char nm[12];
    snprintf(nm, sizeof(nm), "%d:", i + 1);
    M_BOX(GP_LEFT,
      gpLabel(nm);
      snprintf(nm, sizeof(nm), "%s%d", pLux, i);
      GP.NUMBER(nm, "", lux[i], "70px", i == 0);
      snprintf(nm, sizeof(nm), "%s%d", pPct, i);
      gpSlider(nm, pct[i], 0, 100, 1, 0, GP_BLUE);
      if (i > 0 && n > 2) {
        snprintf(nm, sizeof(nm), "%s%d", pRm, i);
        gpButtonMini(nm, "X", "", GP_RED, "20px", 0, 1);
      }
    );
  }
  if (n < BRIGHT_MAX_LEVELS) {
    gpButtonMini(addId, BRIGHT_ADD[mydata.lng], "", GP_BLUE, "90px", 0, 1);
    GP.BREAK();
  }
}

// Обработка полей levelRows. Возвращает яркость (%) изменённого уровня для предпросмотра или -1.
int levelActions(const char* pLux, const char* pPct, const char* pRm, const char* addId, uint16_t* lux, byte* pct, byte& n, byte& cur)
{
  int preview = -1;
  for (byte i = 0; i < n; i++) {
    char nm[12];
    snprintf(nm, sizeof(nm), "%s%d", pLux, i);
    if (i > 0 && ui.click(nm)) lux[i] = constrain(ui.getInt(nm), 0, 65535);
    snprintf(nm, sizeof(nm), "%s%d", pPct, i);
    if (ui.click(nm)) {
      pct[i] = constrain(ui.getInt(nm), 0, 100);
      preview = pct[i];
    }
    snprintf(nm, sizeof(nm), "%s%d", pRm, i);
    if (i > 0 && n > 2 && ui.click(nm)) {
      for (byte j = i; j < n - 1; j++) {
        lux[j] = lux[j + 1];
        pct[j] = pct[j + 1];
      }
      n--;
      if (cur >= n) cur = n - 1;
      break;
    }
  }
  if (ui.click(addId) && n < BRIGHT_MAX_LEVELS) {
    uint32_t last = lux[n - 1];
    lux[n] = (uint16_t)min<uint32_t>(last ? last * 2 : 10, 65535);
    pct[n] = pct[n - 1];
    n++;
  }
  return preview;
}

// Таблица датчиков narodmon: слева имя (переносится) и вид датчика мелко под ним,
// справа значение без переноса. live — значения обновляются на странице (label id=nrdN).
// Вызывать под srcMutex.
void narodTable(bool live) {
  if (!narod_count) return;
  GP.SEND(F("<table style='width:100%;border-collapse:collapse;table-layout:fixed'>"));
  for (byte i = 0; i < narod_count; i++) {
    const NarodSensor& s = narod_sensors[i];
    String row = F("<tr><td style='text-align:left;padding:3px 0;overflow-wrap:anywhere'>");
    row += s.name;
    row += F("<br><small style='opacity:.6'>");
    row += NAROD_KIND_NAMES[mydata.lng][narodKind(s.type, s.unit)];
    row += F("</small></td><td style='width:38%;text-align:right;white-space:nowrap;vertical-align:middle;color:#3b3ebd'>");
    if (live) {
      row += F("<label id='nrd");
      row += i;
      row += F("' style='color:#3b3ebd'>");
    }
    row += narodWebValue(s);
    if (live) row += F("</label>");
    row += F("</td></tr>");
    GP.SEND(row);
  }
  GP.SEND(F("</table>"));
}

// Значение из веб-запроса в допустимых пределах (страница ограничивает их только в браузере)
template <typename T>
bool clickClamp(const char* name, T& v, long lo, long hi) {
  if (!ui.click(name)) return false;
  v = (T)constrain((long)ui.getInt(name), lo, hi);
  return true;
}

void alarmDefaults(AlarmCfg& a);   // settings_migrate.h
void waveDefaults();               // settings_migrate.h

// JS для живого обновления кнопки «Старт / Стоп» (через скрытый _eval в GP.UPDATE)
String testButtonJs(const char* id, bool playing) {
  String js = F("var b=getEl('");
  js += id;
  js += F("');if(b){b.innerHTML='");
  js += playing ? ALARM_TEST_STOP[mydata.lng] : ALARM_TEST_START[mydata.lng];
  js += F("';b.style.background='");
  js += FPSTR(playing ? GP_RED : GP_GREEN);
  js += F("';}");
  return js;
}
