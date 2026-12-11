#include "fm_presets.h"
#include <Preferences.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* ===========================================================================
 * §8.33 FM 预置台表实现
 * 静态数组（64 台 × 37B ≈ 2.4 KB），不做动态分配：搜台/导入都在
 * 固定内存里完成，不会像动态表那样在长期运行后产生堆碎片。
 * =========================================================================== */
const FmPreset* fm_preset_list  = nullptr;
uint16_t        fm_preset_count = 0;

static FmPreset s_list[FM_PRESET_MAX];
static bool     s_lastSaved = true;
static bool     s_lastVerified = true;

/* ===========================================================================
 * ★§8.35 实机崩溃修复：启动栈溢出（Guru Meditation / LoadProhibited 0xffffffff）★
 *
 * 症状：开机打印完「[FM] 预置台：无历史记录」立刻重启，七次 backtrace
 * 完全一致，EXCVADDR = A2 = A11 = 0xffffffff。
 *
 * 根因：ESP32 Arduino 3.x 的 loopTask 默认栈只有 8192 字节，而本文件
 * 原先在函数里放了大数组：
 *   fm_presets_init()   char buf[4096] + FmPreset tmp[64](2368)  ≈ 6.6 KB
 *   import_csv()        tmp + sorted + backup 三份 64 台         ≈ 7.2 KB
 *   commit_scan()       out + backup                             ≈ 4.8 KB
 *   persist()           char back[4096]                          ≈ 4.0 KB
 * 加上 setup→app_state_load→nvs_load 调用链（Preferences / String 等），
 * 直接把 8 KB 栈踩穿；函数返回时返回地址 / 参数寄存器被写成 0xffffffff，
 * 于是 LoadProhibited 读 0xffffffff，串口日志还来不及 flush 就复位。
 *
 * 修法：工作区全部提到模块级 static（BSS），栈帧回落到几十字节。
 * 本模块入口都在同一个 loopTask 里串行调用（setup / 主循环搜台 /
 * web_loop 的 API），不存在重入；每个函数入口显式 memset，保证 PC 测试
 * 反复调用 fm_presets_init() 模拟重启也干净。静态区合计约 16 KB，
 * ESP32-S3 内部 SRAM 完全放得下，比 heap 更稳、无碎片。
 * =========================================================================== */
static char     s_workCsv[FM_PRESETS_CSV_MAX];      /* NVS 载入 / 写后回读 */
static FmPreset s_workTmp[FM_PRESET_MAX];           /* parse_into 输出 */
static FmPreset s_workSorted[FM_PRESET_MAX];        /* import 排序副本 */
static FmPreset s_workBackup[FM_PRESET_MAX];        /* 操作回滚备份 */
static FmPreset s_workOut[FM_PRESET_MAX];           /* commit_scan 新表 */
static char     s_workNote[96];
static char     s_workName[FM_PRESET_NAME_MAX + 1];

/* ---------------- 默认存储：NVS 单条字符串 ---------------- */
static bool nvs_save(const char* csv, void*) {
  Preferences p;
  if (!p.begin("trifm", false)) return false;
  size_t n = p.putString("csv", csv);
  p.end();
  return n > 0;
}
static bool nvs_load(char* out, size_t cap, void*) {
  Preferences p;
  if (!p.begin("trifm", true)) return false;
  if (!p.isKey("csv")) { p.end(); return false; }
  String s = p.getString("csv", "");
  p.end();
  size_t n = s.length();
  if (n == 0 || n >= cap) return false;
  memcpy(out, s.c_str(), n + 1);
  return true;
}
static const FmPresetStore s_defaultStore = {
  nvs_save, nvs_load, nullptr, "NVS(trifm)"
};
static const FmPresetStore* s_store = &s_defaultStore;

void fm_presets_set_store(const FmPresetStore* s) {
  s_store = s ? s : &s_defaultStore;
}

bool        fm_presets_last_saved()    { return s_lastSaved; }
bool        fm_presets_last_verified() { return s_lastVerified; }
const char* fm_presets_storage_name()  { return s_store->name ? s_store->name : "NVS"; }
uint16_t    fm_presets_count()         { return fm_preset_count; }
const FmPreset* fm_presets_list()      { return s_list; }

/* ---------------- 小工具 ---------------- */
static void utf8_trim(char* s, size_t maxBytes) {
  size_t n = strlen(s);
  if (n <= maxBytes) return;
  size_t i = maxBytes;
  /* 回退到完整 UTF-8 字符边界，避免把汉字截成半个字符 */
  while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
  s[i] = '\0';
}

static void default_name(uint32_t f, char* out, size_t cap) {
  snprintf(out, cap, "%s %lu.%02lu", FM_PRESET_DEFAULT_NAME,
           (unsigned long)(f / 1000), (unsigned long)((f % 1000) / 10));
}

static bool freq_valid(uint32_t f) {
  return f >= FM_MIN_KHZ && f <= FM_MAX_KHZ;
}

/* 频率列解析：支持 MHz 十进制（101.10 / 98.0）与 kHz 整数（101100） */
static bool parse_freq(const char* s, uint32_t& out) {
  if (!s || !s[0]) return false;
  char* end = nullptr;
  double v = strtod(s, &end);
  if (end == s || v <= 0) return false;
  while (*end == ' ' || *end == '\t') end++;
  if (*end != '\0') return false;
  uint32_t f;
  if (strchr(s, '.') != nullptr || v < 1000.0)
    f = (uint32_t)(v * 1000.0 + 0.5);   /* MHz → kHz，四舍五入 */
  else
    f = (uint32_t)v;                    /* 已经是 kHz */
  if (!freq_valid(f)) return false;
  out = f;
  return true;
}

/* 按频率升序插入排序；同频去重（保留先出现的名称） */
static void sort_unique() {
  for (uint16_t i = 1; i < fm_preset_count; i++) {
    FmPreset key = s_list[i];
    int j = (int)i - 1;
    while (j >= 0 && s_list[j].freqKhz > key.freqKhz) {
      s_list[j + 1] = s_list[j];
      j--;
    }
    s_list[j + 1] = key;
  }
  uint16_t w = 0;
  for (uint16_t i = 0; i < fm_preset_count; i++) {
    if (w > 0 && s_list[w - 1].freqKhz == s_list[i].freqKhz) continue;
    if (w != i) s_list[w] = s_list[i];
    w++;
  }
  fm_preset_count = w;
  fm_preset_list = fm_preset_count ? s_list : nullptr;
}

/* ---------------- CSV 导出 ---------------- */
static void csv_field(String& out, const char* s) {
  bool q = false;
  for (const char* p = s; *p; p++)
    if (*p == ',' || *p == '"' || *p == '\r' || *p == '\n') { q = true; break; }
  if (!q) { out += s; return; }
  out += '"';
  for (const char* p = s; *p; p++) {
    if (*p == '"') out += '"';
    out += *p;
  }
  out += '"';
}

static String build_csv() {
  String out = "freq,name\r\n";
  char f[16];
  for (uint16_t i = 0; i < fm_preset_count; i++) {
    snprintf(f, sizeof(f), "%lu.%02lu",
             (unsigned long)(s_list[i].freqKhz / 1000),
             (unsigned long)((s_list[i].freqKhz % 1000) / 10));
    out += f; out += ',';
    csv_field(out, s_list[i].name);
    out += "\r\n";
  }
  return out;
}

String fm_presets_export_csv() { return build_csv(); }
size_t fm_presets_csv_bytes()  { return build_csv().length(); }

/* ---------------- CSV 解析 ---------------- */
/* 取一行内的一个 CSV 字段：支持 "..." 包裹与 "" 转义 */
static bool take_field(const char*& p, const char* end, char* out, size_t cap) {
  size_t n = 0;
  bool quoted = false;
  if (p < end && *p == '"') { quoted = true; p++; }
  while (p < end) {
    char c = *p;
    if (quoted && c == '"') {
      if (p + 1 < end && p[1] == '"') {           /* "" → 单个 " */
        if (n + 1 < cap) out[n++] = '"';
        p += 2;
        continue;
      }
      p++;                                          /* 结束引号 */
      quoted = false;
      /* 跳到分隔符 */
      while (p < end && *p != ',') p++;
      break;
    }
    if (!quoted && c == ',') break;
    if (n + 1 < cap) out[n++] = c;
    p++;
  }
  out[n] = '\0';
  if (p < end && *p == ',') p++;
  return true;
}

static bool is_header(const char* a, const char* b) {
  /* 首行形如 freq,name / 频率,名称 一律当表头跳过 */
  return (strcasecmp(a, "freq") == 0 || strcmp(a, "频率") == 0) &&
         (strcasecmp(b, "name") == 0 || strcmp(b, "名称") == 0 ||
          strcmp(b, "台名") == 0 || b[0] == '\0');
}

static uint16_t parse_into(const char* csv, size_t len, FmPreset* out,
                           char* report, size_t rlen) {
  uint16_t n = 0;
  const char* p = csv;
  const char* end = csv + len;
  bool firstLine = true;
  while (p < end) {
    const char* nl = p;
    while (nl < end && *nl != '\r' && *nl != '\n') nl++;
    size_t L = (size_t)(nl - p);
    /* 跳过空行与注释行 */
    if (L == 0 || p[0] == '#') {
      while (nl < end && (*nl == '\r' || *nl == '\n')) nl++;
      p = nl; continue;              /* 注释/空行不占用「首行表头」判定 */
    }
    char a[64] = {0}, b[FM_PRESET_NAME_MAX * 2 + 2] = {0};
    const char* q = p;
    take_field(q, nl, a, sizeof(a));
    take_field(q, nl, b, sizeof(b));
    /* 去掉字段首尾空白 */
    char* ax = a; while (*ax == ' ' || *ax == '\t') ax++;
    char* bx = b; while (*bx == ' ' || *bx == '\t') bx++;

    if (firstLine && (is_header(ax, bx) || strcasecmp(ax, "freq") == 0)) {
      firstLine = false;
      while (nl < end && (*nl == '\r' || *nl == '\n')) nl++;
      p = nl; continue;
    }
    firstLine = false;

    uint32_t f = 0;
    if (!parse_freq(ax, f)) {
      /* 单列且是注释/无效 → 跳过，不整份拒绝 */
      while (nl < end && (*nl == '\r' || *nl == '\n')) nl++;
      p = nl; continue;
    }
    if (n >= FM_PRESET_MAX) {
      snprintf(report, rlen, "达到 %u 台上限，多余行已忽略", (unsigned)FM_PRESET_MAX);
      break;
    }
    out[n].freqKhz = f;
    if (bx[0]) {
      snprintf(out[n].name, sizeof(out[n].name), "%s", bx);
      utf8_trim(out[n].name, FM_PRESET_NAME_MAX);
    } else {
      default_name(f, out[n].name, sizeof(out[n].name));
    }
    n++;
    while (nl < end && (*nl == '\r' || *nl == '\n')) nl++;
    p = nl;
  }
  return n;
}

/* ---------------- 落盘 ---------------- */
static bool persist(const String& csv, char* report, size_t rlen) {
  if (csv.length() >= FM_PRESETS_CSV_MAX) {
    snprintf(report, rlen, "失败：CSV %u 字节超过 %u 上限",
             (unsigned)csv.length(), (unsigned)FM_PRESETS_CSV_MAX);
    s_lastSaved = s_lastVerified = false;
    return false;
  }
  bool ok = s_store->save ? s_store->save(csv.c_str(), s_store->ctx) : true;
  s_lastSaved = ok;
  s_lastVerified = ok;
  if (ok && s_store->load) {
    /* ★§8.35：4KB 回读缓冲改静态工作区★ */
    char* back = s_workCsv;
    memset(back, 0, sizeof(s_workCsv));
    if (s_store->load(back, sizeof(s_workCsv), s_store->ctx))
      s_lastVerified = (strcmp(back, csv.c_str()) == 0);
    else
      s_lastVerified = false;
  }
  if (!ok) snprintf(report, rlen, "失败：写入 NVS 未成功（重启会丢）");
  return ok;
}

static void replace_list(const FmPreset* src, uint16_t n) {
  fm_preset_count = n > FM_PRESET_MAX ? FM_PRESET_MAX : n;
  for (uint16_t i = 0; i < fm_preset_count; i++) s_list[i] = src[i];
  sort_unique();
}

/* ---------------- 对外操作 ---------------- */
bool fm_presets_import_csv(const char* csv, size_t len, char* report, size_t rlen) {
  if (!csv || len == 0) { snprintf(report, rlen, "失败：CSV 内容为空"); return false; }
  if (len >= FM_PRESETS_CSV_MAX) {
    snprintf(report, rlen, "失败：%u 字节超过 %u 上限",
             (unsigned)len, (unsigned)FM_PRESETS_CSV_MAX);
    return false;
  }
  /* ★§8.35：三份 64 台数组原本共约 7.2KB 压在栈上 → 静态工作区★ */
  FmPreset* tmp = s_workTmp;
  memset(tmp, 0, sizeof(s_workTmp));
  char* note = s_workNote;
  memset(note, 0, sizeof(s_workNote));
  uint16_t n = parse_into(csv, len, tmp, note, sizeof(s_workNote));
  FmPreset* sorted = s_workSorted;
  memcpy(sorted, tmp, sizeof(s_workSorted));
  /* 先排序去重再落盘：导出的 CSV 始终是规范升序 */
  FmPreset* view = sorted;
  uint16_t savedCount = fm_preset_count;
  FmPreset* backup = s_workBackup;
  memcpy(backup, s_list, sizeof(s_workBackup));
  replace_list(view, n);
  String norm = build_csv();
  bool ok = persist(norm, report, rlen);
  if (!ok) { /* 回滚内存表，避免「界面变了但没落盘」 */
    fm_preset_count = savedCount;
    memcpy(s_list, backup, sizeof(s_workBackup));
    fm_preset_list = fm_preset_count ? s_list : nullptr;
    return false;
  }
  snprintf(report, rlen, "导入成功 · %u 台 · %u 字节 · 已存 %s · 回读校验%s%s",
           (unsigned)fm_preset_count, (unsigned)norm.length(),
           fm_presets_storage_name(), s_lastVerified ? "通过" : "未通过",
           note[0] ? " · " : "");
  if (note[0]) strncat(report, note, rlen - strlen(report) - 1);
  return true;
}

bool fm_presets_add(uint32_t freqKhz, const char* name, char* report, size_t rlen) {
  if (!freq_valid(freqKhz)) { snprintf(report, rlen, "失败：频率须在 75.00~108.00 MHz"); return false; }
  if (fm_preset_count >= FM_PRESET_MAX) { snprintf(report, rlen, "失败：已达 %u 台上限", (unsigned)FM_PRESET_MAX); return false; }
  int at = fm_presets_find(freqKhz);
  if (at >= 0) { snprintf(report, rlen, "该频率已存在（第 %d 台），请直接改名", at + 1); return false; }
  FmPreset* backup = s_workBackup; uint16_t saved = fm_preset_count;
  memcpy(backup, s_list, sizeof(s_workBackup));
  s_list[fm_preset_count].freqKhz = freqKhz;
  if (name && name[0]) {
    snprintf(s_list[fm_preset_count].name, sizeof(s_list[fm_preset_count].name), "%s", name);
    utf8_trim(s_list[fm_preset_count].name, FM_PRESET_NAME_MAX);
  } else default_name(freqKhz, s_list[fm_preset_count].name, sizeof(s_list[fm_preset_count].name));
  fm_preset_count++;
  sort_unique();
  String norm = build_csv();
  if (!persist(norm, report, rlen)) {
    fm_preset_count = saved; memcpy(s_list, backup, sizeof(s_workBackup));
    fm_preset_list = fm_preset_count ? s_list : nullptr;
    return false;
  }
  snprintf(report, rlen, "已添加 %lu.%02lu MHz · 当前 %u 台 · 重启保留",
           (unsigned long)(freqKhz / 1000), (unsigned long)((freqKhz % 1000) / 10),
           (unsigned)fm_preset_count);
  return true;
}

bool fm_presets_rename(uint16_t idx1, const char* name, char* report, size_t rlen) {
  if (idx1 < 1 || idx1 > fm_preset_count) { snprintf(report, rlen, "失败：序号越界"); return false; }
  if (!name) { snprintf(report, rlen, "失败：台名为空"); return false; }
  char* backup = s_workName;
  snprintf(backup, sizeof(s_workName), "%s", s_list[idx1 - 1].name);
  snprintf(s_list[idx1 - 1].name, sizeof(s_list[idx1 - 1].name), "%s", name);
  utf8_trim(s_list[idx1 - 1].name, FM_PRESET_NAME_MAX);
  if (!s_list[idx1 - 1].name[0]) default_name(s_list[idx1 - 1].freqKhz,
                                              s_list[idx1 - 1].name,
                                              sizeof(s_list[idx1 - 1].name));
  String norm = build_csv();
  if (!persist(norm, report, rlen)) {
    snprintf(s_list[idx1 - 1].name, sizeof(s_list[idx1 - 1].name), "%s", backup);
    return false;
  }
  snprintf(report, rlen, "第 %u 台已改名「%s」· 重启保留", (unsigned)idx1, s_list[idx1 - 1].name);
  return true;
}

bool fm_presets_set_freq(uint16_t idx1, uint32_t freqKhz, char* report, size_t rlen) {
  if (idx1 < 1 || idx1 > fm_preset_count) { snprintf(report, rlen, "失败：序号越界"); return false; }
  if (!freq_valid(freqKhz)) { snprintf(report, rlen, "失败：频率须在 75.00~108.00 MHz"); return false; }
  FmPreset* backup = s_workBackup; uint16_t saved = fm_preset_count;
  memcpy(backup, s_list, sizeof(s_workBackup));
  s_list[idx1 - 1].freqKhz = freqKhz;
  sort_unique();
  String norm = build_csv();
  if (!persist(norm, report, rlen)) {
    fm_preset_count = saved; memcpy(s_list, backup, sizeof(s_workBackup));
    fm_preset_list = fm_preset_count ? s_list : nullptr;
    return false;
  }
  snprintf(report, rlen, "第 %u 台频率改为 %lu.%02lu MHz", (unsigned)idx1,
           (unsigned long)(freqKhz / 1000), (unsigned long)((freqKhz % 1000) / 10));
  return true;
}

bool fm_presets_remove(uint16_t idx1, char* report, size_t rlen) {
  if (idx1 < 1 || idx1 > fm_preset_count) { snprintf(report, rlen, "失败：序号越界"); return false; }
  FmPreset* backup = s_workBackup; uint16_t saved = fm_preset_count;
  memcpy(backup, s_list, sizeof(s_workBackup));
  for (uint16_t i = idx1 - 1; i + 1 < fm_preset_count; i++) s_list[i] = s_list[i + 1];
  fm_preset_count--;
  fm_preset_list = fm_preset_count ? s_list : nullptr;
  String norm = build_csv();
  if (!persist(norm, report, rlen)) {
    fm_preset_count = saved; memcpy(s_list, backup, sizeof(s_workBackup));
    fm_preset_list = fm_preset_count ? s_list : nullptr;
    return false;
  }
  snprintf(report, rlen, "已删除第 %u 台 · 剩余 %u 台", (unsigned)idx1, (unsigned)fm_preset_count);
  return true;
}

bool fm_presets_clear(char* report, size_t rlen) {
  FmPreset* backup = s_workBackup; uint16_t saved = fm_preset_count;
  memcpy(backup, s_list, sizeof(s_workBackup));
  fm_preset_count = 0; fm_preset_list = nullptr;
  String norm = build_csv();
  if (!persist(norm, report, rlen)) {
    fm_preset_count = saved; memcpy(s_list, backup, sizeof(s_workBackup));
    fm_preset_list = fm_preset_count ? s_list : nullptr;
    return false;
  }
  snprintf(report, rlen, "已清空 FM 预置台（建议先导出 CSV 备份）");
  return true;
}

int fm_presets_find(uint32_t freqKhz) {
  for (uint16_t i = 0; i < fm_preset_count; i++)
    if (s_list[i].freqKhz == freqKhz) return (int)i;
  return -1;
}

/* ★ 搜台自动保存：覆盖模式保留同频旧名，追加模式只补新频点 ★ */
bool fm_presets_commit_scan(const uint32_t* freqs, uint16_t n, bool append,
                            char* report, size_t rlen) {
  /* =====================================================================
   * ★§8.34 覆盖语义（按实机要求修订）★
   *   「下次执行自动全局搜索后，将上次记忆的频率清空，并记录新搜索到的
   *    频率」→ append=false（长按 A / fmscan overwrite / WEB 全局搜台）
   *    时 ★整张旧表作废★：频率、台名、顺序全部丢弃，只写本次 freqs[]，
   *    台名一律重新生成为「FM 101.10」默认名。
   *   append=true（追加搜台）仍保留旧表与用户编辑过的台名，只补新频点。
   *   ★n==0 也照常清空并落盘★：用户要的就是「清空上次记忆」，天线没插
   *   / 限值过高时列表变空、提示调低限值重试，而不是偷偷留着旧表。
   *   旧版（§8.33）的「覆盖保留同频旧名 + 空结果不清表」已按本轮要求
   *   移除；WEB 改名请在搜台完成之后进行，或改用「追加搜台」。
   * ===================================================================== */
  uint16_t oldCount = fm_preset_count;
  /* ★§8.35：新表 + 备份两份 64 台数组改静态工作区★ */
  FmPreset* out = s_workOut;
  memset(out, 0, sizeof(s_workOut));
  uint16_t m = 0;

  if (append) {
    for (uint16_t i = 0; i < oldCount && m < FM_PRESET_MAX; i++) out[m++] = s_list[i];
  }
  /* 覆盖时 out 从空开始 → 上次记忆的频率与台名全部清空 */
  for (uint16_t i = 0; i < n && m < FM_PRESET_MAX; i++) {
    uint32_t f = freqs[i];
    if (!freq_valid(f)) continue;
    bool dup = false;
    for (uint16_t k = 0; k < m; k++) if (out[k].freqKhz == f) { dup = true; break; }
    if (dup) continue;
    out[m].freqKhz = f;
    default_name(f, out[m].name, sizeof(out[m].name));   /* 不沿用旧表台名 */
    m++;
  }

  FmPreset* backup = s_workBackup;
  memcpy(backup, s_list, sizeof(s_workBackup));
  replace_list(out, m);
  String norm = build_csv();
  if (!persist(norm, report, rlen)) {
    /* 落盘失败 → 回滚内存表，避免出现「界面变了但重启会丢」 */
    fm_preset_count = oldCount;
    memcpy(s_list, backup, sizeof(s_workBackup));
    fm_preset_list = fm_preset_count ? s_list : nullptr;
    return false;
  }
  if (!append) {
    snprintf(report, rlen,
             "自动保存完成 · 已清空上次 %u 台记忆 · 本次记录 %u 台 · 列表共 %u 台 · 重启保留%s",
             (unsigned)oldCount, (unsigned)n, (unsigned)fm_preset_count,
             (n == 0) ? " · 本次 0 台，可调低信号限值重试" : "");
  } else {
    snprintf(report, rlen,
             "自动保存完成 · 本次 %u 台 · 追加后列表共 %u 台 · 重启保留",
             (unsigned)n, (unsigned)fm_preset_count);
  }
  return true;
}

void fm_presets_init() {
  fm_preset_count = 0;
  fm_preset_list = nullptr;
  s_lastSaved = s_lastVerified = true;
  if (!s_store->load) return;
  /* ★§8.35 崩溃根因就在这里★：原 char buf[4096] + FmPreset tmp[64]
   * 共约 6.6KB 压在 8KB 的 loopTask 栈上。改静态工作区后本函数栈帧
   * 只剩几十字节；每次调用显式清零，模拟重启也不会读到旧残留。 */
  char* buf = s_workCsv;
  memset(buf, 0, sizeof(s_workCsv));
  if (!s_store->load(buf, sizeof(s_workCsv), s_store->ctx)) {
    Serial.printf("[FM] 预置台：无历史记录，等待长按 A 全局搜台\n");
    return;
  }
  char* note = s_workNote;
  memset(note, 0, sizeof(s_workNote));
  /* ★§8.35：三份 64 台数组原本共约 7.2KB 压在栈上 → 静态工作区★ */
  FmPreset* tmp = s_workTmp;
  memset(tmp, 0, sizeof(s_workTmp));
  uint16_t n = parse_into(buf, strlen(buf), tmp, note, sizeof(s_workNote));
  replace_list(tmp, n);
  Serial.printf("[FM] 预置台：从 %s 恢复 %u 台\n",
                fm_presets_storage_name(), (unsigned)fm_preset_count);
}
