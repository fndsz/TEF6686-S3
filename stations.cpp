#include "stations.h"
#include <Preferences.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <strings.h>
#include <ctype.h>

/* 全局视图：从「编译期 const 数组」改为「运行期指针 + 变量台数」。
 * config.h 里 extern 声明同步改了，所有调用点 station_list[i] 语法不变。 */
const Station* station_list = nullptr;
uint16_t       station_count = 0;

static char*     s_pool = nullptr;     /* name\0url\0... 连续池，Station 指向池内 */
static Station*  s_list = nullptr;     /* 动态数组，长度 = station_count */
static bool      s_initialized = false; /* 区分「从未载入」与「载入/清空成 0 台」 */

/* ★§8.57 出厂默认网络电台清单 = 用户导入的 RadioS3_stations.csv★
 * 48 台 / 规范 CSV 3317 字节（30K 上限内，台数不限）。
 * 来源：用户给的「名称,URL」两列表，表头归一为固件标准 name,url，
 * 每行 CRLF；含 37 条 HLS .m3u8、11 条 MP3/直链、34 条 https、
 * 带 query 的长 URL、IP:端口直链，全部原样保留、零去重零改写。
 * 只在「文件系统 / 旧 NVS 都没有任何记录」的首次开机载入，
 * 不写盘（等用户第一次改动才落盘）；已经导入过列表的设备
 * 开机读文件优先，不会被这份默认表覆盖；一键清除后重启仍是 0 台。
 * 同步文件：工程根 RadioS3_stations.csv（可直接 WEB 导入/导出对照）。 */
static const char DEFAULT_CSV[] =
  "name,url\r\n"
  "古典音乐,http://icecast.omroep.nl/radio4-bb-mp3\r\n"
  "CNR中国之声,http://ngcdn001.cnr.cn/live/zgzs/index.m3u8\r\n"
  "CNR世界华声,http://sk.cri.cn/hxfh.m3u8\r\n"
  "CNR经济之声,http://ngcdn002.cnr.cn/live/jjzs/index.m3u8\r\n"
  "CNR音乐之声,https://ngcdn001.cnr.cn/live/yyzs/index.m3u8\r\n"
  "CNR香港之声,http://ngcdn002.cnr.cn/live/xgzs/index.m3u8\r\n"
  "经典音乐广播,http://satellitepull.cnr.cn/live/wxdszs/playlist.m3u8?wsSession=d8a4b41c6557ba30cfeebcdb-174709298057895&wsIPSercert=29f90b67755e3a4646651f7aa8eb5fd6\r\n"
  "新闻听天下,http://lhttp.qingting.fm/live/20500169/64k.mp3\r\n"
  "央视1综合伴音,https://piccpndali.v.myalicdn.com/audio/cctv1_2.m3u8\r\n"
  "央视2财经伴音,https://piccpndali.v.myalicdn.com/audio/cctv2_2.m3u8\r\n"
  "央视3综艺伴音,https://piccpndali.v.myalicdn.com/audio/cctv3_2.m3u8\r\n"
  "央视4中文国际伴音,https://piccpndali.v.myalicdn.com/audio/cctv4_2.m3u8\r\n"
  "央视5体育伴音,https://piccpndali.v.myalicdn.com/audio/cctv5_2.m3u8\r\n"
  "央视6电影伴音,https://piccpndali.v.myalicdn.com/audio/cctv6_2.m3u8\r\n"
  "央视7国防军事伴音,https://piccpndali.v.myalicdn.com/audio/cctv7_2.m3u8\r\n"
  "央视8电视剧伴音,https://piccpndali.v.myalicdn.com/audio/cctv8_2.m3u8\r\n"
  "央视9记录伴音,https://piccpndali.v.myalicdn.com/audio/cctv9_2.m3u8\r\n"
  "央视10科教伴音,https://piccpndali.v.myalicdn.com/audio/cctv10_2.m3u8\r\n"
  "央视11戏曲伴音,https://piccpndali.v.myalicdn.com/audio/cctv11_2.m3u8\r\n"
  "央视12社会与法伴音,https://piccpndali.v.myalicdn.com/audio/cctv12_2.m3u8\r\n"
  "央视13新闻伴音,https://piccpndali.v.myalicdn.com/audio/cctv13_2.m3u8\r\n"
  "央视14台伴音,https://piccpndali.v.myalicdn.com/audio/cctv14_2.m3u8\r\n"
  "央视15台伴音,https://piccpndali.v.myalicdn.com/audio/cctv15_2.m3u8\r\n"
  "北京卫视,https://piccpndali.v.myalicdn.com/audio/btv1_2.m3u8\r\n"
  "重庆卫视,https://piccpndali.v.myalicdn.com/audio/chongqing_2.m3u8\r\n"
  "东方卫视,https://piccpndali.v.myalicdn.com/audio/dongfang_2.m3u8\r\n"
  "东南卫视,https://piccpndali.v.myalicdn.com/audio/dongnan_2.m3u8\r\n"
  "甘肃卫视,https://piccpndali.v.myalicdn.com/audio/gansu_2.m3u8\r\n"
  "广西卫视,https://piccpndali.v.myalicdn.com/audio/guangxi_2.m3u8\r\n"
  "贵州卫视,https://piccpndali.v.myalicdn.com/audio/guizhou_2.m3u8\r\n"
  "黑龙江卫视,https://piccpndali.v.myalicdn.com/audio/heilongjiang_2.m3u8\r\n"
  "河南卫视,https://piccpndali.v.myalicdn.com/audio/henan_2.m3u8\r\n"
  "湖北卫视,https://piccpndali.v.myalicdn.com/audio/hubei_2.m3u8\r\n"
  "江西卫视,https://piccpndali.v.myalicdn.com/audio/jiangxi_2.m3u8\r\n"
  "辽宁卫视,https://piccpndali.v.myalicdn.com/audio/liaoning_2.m3u8\r\n"
  "内蒙古卫视,https://piccpndali.v.myalicdn.com/audio/neimenggu_2.m3u8\r\n"
  "宁夏卫视,https://piccpndali.v.myalicdn.com/audio/ningxia_2.m3u8\r\n"
  "青海卫视,https://piccpndali.v.myalicdn.com/audio/qinghai_2.m3u8\r\n"
  "山西卫视,https://piccpndali.v.myalicdn.com/audio/shan1xi_2.m3u8\r\n"
  "大猫1台怀旧音乐,http://183.220.53.251:7999/01\r\n"
  "大猫2台榜单音乐,http://183.220.53.251:7999/02\r\n"
  "大猫3台轻音乐,http://183.220.53.251:7999/03\r\n"
  "大猫4台随便听,http://183.220.53.251:7999/04\r\n"
  "大猫5台点歌台,http://183.220.53.251:7999/05\r\n"
  "大猫00厂播台,http://183.220.53.251:7999/00\r\n"
  "似曾相识,http://8.137.93.238:8003/live.mp3\r\n"
  "星空电台,https://lhttp-hw.qtfm.cn/live/5022379/64k.mp3\r\n"
  "耳朵的旅行,https://fm.guang.info/listen/ezradio/radio.mp3\r\n";

/* ---------------- 内存分配（N16R8 有 8MB PSRAM，30K CSV 随便放） ---------------- */
static void* big_alloc(size_t n) {
  void* p = ps_malloc(n);
  return p ? p : malloc(n);
}

/* ---------------- 规范 CSV 生成（导出 / 持久化 / 追加都用它） ---------------- */
static void csv_field(String& out, const char* s) {
  if (!s) s = "";
  bool quote = (strpbrk(s, ",\"\r\n") != nullptr);
  if (!quote) { out += s; return; }
  out += '"';
  for (const char* p = s; *p; ++p) {
    if (*p == '"') out += '"';      /* "" 转义 */
    out += *p;
  }
  out += '"';
}

static String build_csv(const Station* list, uint16_t n) {
  String out = "name,url\r\n";
  out.reserve(64 + (size_t)n * 80);
  for (uint16_t i = 0; i < n; i++) {
    csv_field(out, list[i].name);
    out += ",";
    csv_field(out, list[i].url);
    out += "\r\n";
  }
  return out;
}

String stations_export_csv() { return build_csv(s_list, station_count); }

size_t stations_csv_bytes() {
  String s = build_csv(s_list, station_count);
  return s.length();
}

/* ---------------- CSV 解析 ---------------- */
struct Parsed {
  char*     pool;
  Station*  list;
  uint16_t  n;
  uint16_t  rows;
  uint16_t  skipped;
};

/* 取一个字段，写入 dst 并以 '\0' 收尾；p 前进到下一字段起点。
 * 支持双引号包裹、"" 转义、引号内逗号。sep=true 表示后面还有字段。 */
static void decode_field(const char*& p, const char* end, char*& dst, bool& sep) {
  sep = false;
  bool quoted = false;
  if (p < end && *p == '"') { quoted = true; ++p; }
  while (p < end) {
    char c = *p;
    if (quoted) {
      if (c == '"') {
        if (p + 1 < end && p[1] == '"') { *dst++ = '"'; p += 2; continue; }
        quoted = false; ++p; continue;
      }
      *dst++ = c; ++p;
    } else {
      /* ★ 逗号分支必须自己写 '\0' 再返回 ★
       * 早返回若漏掉终止符，第一字段会和紧随写入的第二字段连成一串，
       * station_list[i].name 变成「台名+URL」，UI 与导出都会串字。 */
      if (c == ',') { ++p; sep = true; *dst++ = '\0'; return; }
      *dst++ = c; ++p;
    }
  }
  *dst++ = '\0';
}

static bool is_header(const char* line, size_t L) {
  char first[48] = {0};
  size_t k = 0;
  for (size_t i = 0; i < L && line[i] != ',' && k < sizeof(first) - 1; i++) {
    if (line[i] != '"' && line[i] != ' ' && line[i] != '\t') first[k++] = line[i];
  }
  for (size_t i = 0; i < k; i++) first[i] = (char)tolower((unsigned char)first[i]);
  return strcmp(first, "name") == 0 || strcmp(first, "台名") == 0 ||
         strcmp(first, "名称") == 0;
}

static void free_parsed(Parsed& p) {
  if (p.pool) free(p.pool);
  if (p.list) free(p.list);
  p.pool = nullptr; p.list = nullptr; p.n = 0;
}

/* 两遍扫描：第一遍数行（决定分配大小），第二遍解码。
 * 行数不设上限 —— 只受 30K CSV 总字节数约束。 */
static bool parse_csv(const char* csv, size_t len, Parsed& out) {
  memset(&out, 0, sizeof(out));
  if (!csv || len == 0) return true;      /* 空 CSV = 0 台，合法（一键清除） */

  const char* end = csv + len;
  size_t rows = 0;
  bool first = true;
  for (const char* p = csv; p < end; ) {
    const char* e = (const char*)memchr(p, '\n', (size_t)(end - p));
    if (!e) e = end;
    size_t L = (size_t)(e - p);
    if (L && p[L - 1] == '\r') --L;
    size_t nz = 0;
    for (size_t i = 0; i < L; i++) if (p[i] != ' ' && p[i] != '\t') { nz = 1; break; }
    if (first && nz && is_header(p, L)) { first = false; p = (e < end) ? e + 1 : end; continue; }
    if (nz && p[0] != '#') ++rows;
    first = false;
    p = (e < end) ? e + 1 : end;
  }

  /* 池大小 = 解码后字段（<= 原长）+ 每行最多 2 个自动台名（各 ~13B）+ 冗余 */
  size_t poolSize = len + rows * 32u + 64u;
  out.pool = (char*)big_alloc(poolSize);
  out.list = rows ? (Station*)big_alloc(rows * sizeof(Station)) : nullptr;
  if (!out.pool || (rows && !out.list)) { free_parsed(out); return false; }
  memset(out.list, 0, rows * sizeof(Station));

  char* dst = out.pool;
  bool first2 = true;
  for (const char* p = csv; p < end; ) {
    const char* line = p;
    const char* e = (const char*)memchr(p, '\n', (size_t)(end - p));
    if (!e) e = end;
    size_t L = (size_t)(e - line);
    if (L && line[L - 1] == '\r') --L;
    p = (e < end) ? e + 1 : end;                 /* 先前进，后面只依赖 line/L */

    size_t nz = 0;
    for (size_t i = 0; i < L; i++) if (line[i] != ' ' && line[i] != '\t') { nz = 1; break; }
    if (first2 && nz && is_header(line, L)) { first2 = false; continue; }
    first2 = false;
    if (!nz || L == 0 || line[0] == '#') continue;

    const char* q    = line;
    const char* qend = line + L;
    char* f1 = dst;
    bool sep = false;
    decode_field(q, qend, dst, sep);             /* 第一列 */

    char *name = nullptr, *url = nullptr;
    if (!sep) {
      /* 只有一列 → 当作 URL，台名自动生成 */
      url  = f1;
      name = dst;
      int w = snprintf(dst, 32, "电台 %u", (unsigned)(out.n + 1));
      dst += (size_t)w + 1;
    } else {
      name = f1;
      char* f2 = dst;
      bool sep2 = false;
      decode_field(q, qend, dst, sep2);         /* 第二列 = URL */
      url = f2;
    }
    if (!url[0]) { dst = f1; out.skipped++; continue; }   /* 回滚这行 */
    if (!name[0]) {
      name = dst;
      int w = snprintf(dst, 32, "电台 %u", (unsigned)(out.n + 1));
      dst += (size_t)w + 1;
    }
    out.list[out.n].name = name;
    out.list[out.n].url  = url;
    out.n++;
  }
  out.rows = (uint16_t)rows;
  return true;
}

/* ---------------- 替换全局视图 ---------------- */
static void replace_view(Parsed& p) {
  if (s_pool) free(s_pool);
  if (s_list) free(s_list);
  s_pool  = p.pool;
  s_list  = p.list;
  station_list  = s_list;
  station_count = p.n;
  s_initialized = true;
  p.pool = nullptr; p.list = nullptr;     /* 所有权已转移 */
}

/* ==========================================================================
 * 持久化层 v13：文件系统主存 + 原子替换 + 写后回读校验
 * --------------------------------------------------------------------------
 * 为什么不用 NVS 分块了：
 *   arduino-esp32 默认分区表 nvs 分区是 0x5000 = 20480 B，且 NVS 每次写
 *   都保留旧副本直到页压缩。旧实现 16×2000 = 32000 B 根本装不下：
 *   putString 写到第 7~8 块返回 0，nvs_save 提前 return false，但 csvn /
 *   csvlen 在函数末尾才写 → NVS 留下「旧块数 + 部分新块」的不一致状态，
 *   重启 nvs_load 读出混合内容，解析失败 → 回退默认清单 = 「重启丢失」。
 *   官方 NVS 文档也明确：大字符串/频繁重写的数据应改用文件系统。
 *
 * 现在：整份 CSV 写成一个带校验头的文件，先写 .tmp 并回读校验，
 * 再 rename 成正式文件，再回读一次。任何一步失败都不动内存里已解析的
 * 列表，但 WEB 会明确报「重启会丢失」，不再假装成功。
 * ========================================================================== */
#include <FS.h>
/* 不同 arduino-esp32 版本内置的文件系统库可能缺一个（例如精简 core 没有
 * FFat）。用 __has_include 条件包含，缺哪个就跳过哪个探测，最差降级 NVS，
 * 绝不会因为少一个头文件而编译失败。 */
#if defined(__has_include)
#  if __has_include(<LittleFS.h>)
#    include <LittleFS.h>
#    define TRS_HAS_LITTLEFS 1
#  endif
#  if __has_include(<FFat.h>)
#    include <FFat.h>
#    define TRS_HAS_FFAT 1
#  endif
#else
#  include <LittleFS.h>
#  include <FFat.h>
#  define TRS_HAS_LITTLEFS 1
#  define TRS_HAS_FFAT 1
#endif
#ifndef TRS_HAS_LITTLEFS
# define TRS_HAS_LITTLEFS 0
#endif
#ifndef TRS_HAS_FFAT
# define TRS_HAS_FFAT 0
#endif

static fs::FS*   s_fs = nullptr;
static const char* s_storage = "NVS(降级)";
static bool      s_lastSaved    = true;
static bool      s_lastVerified = true;

/* 磁盘头：魔数 + 长度 + FNV-1a，用于识别「写了一半」的损坏文件 */
#define TRS_MAGIC "TRS1"
struct TrsHdr { char magic[4]; uint32_t len; uint32_t hash; uint32_t rsv; };

static uint32_t fnv1a(const char* d, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) { h ^= (uint8_t)d[i]; h *= 16777619u; }
  return h;
}

/* 自动探测：Huge APP 方案带 spiffs 分区 → LittleFS；
 * 16M Flash (9.9MB FATFS) 方案带 ffat 分区 → FFat。
 * 两者都没有（自定义分区表）→ 降级 NVS，容量限 12K。 */
static void fs_probe() {
  s_fs = nullptr;
#if TRS_HAS_LITTLEFS
  if (!s_fs && LittleFS.begin(true)) { s_fs = &LittleFS; s_storage = "LittleFS"; }
#endif
#if TRS_HAS_FFAT
  if (!s_fs && FFat.begin(true))     { s_fs = &FFat;     s_storage = "FFat"; }
#endif
  if (!s_fs) s_storage = "NVS(降级)";
  Serial.printf("[NET] 存储介质 %s · %s\n", s_storage,
                s_fs ? STATIONS_FILE : "无文件系统分区，列表上限降为 12K");
}

/* 写 path，并在写完后重新打开逐块回读，校验长度与哈希 */
static bool fs_write_checked(const char* path, const char* csv, size_t len) {
  if (!s_fs) return false;
  TrsHdr h;
  memcpy(h.magic, TRS_MAGIC, 4);
  h.len = (uint32_t)len; h.hash = fnv1a(csv, len); h.rsv = 0;

  File f = s_fs->open(path, "w");
  if (!f) return false;
  bool w1 = f.write((const uint8_t*)&h, sizeof(h)) == sizeof(h);
  bool w2 = (len == 0) || f.write((const uint8_t*)csv, len) == len;
  f.flush(); f.close();
  if (!w1 || !w2) return false;

  File r = s_fs->open(path, "r");
  if (!r) return false;
  TrsHdr rh;
  bool ok = r.read((uint8_t*)&rh, sizeof(rh)) == sizeof(rh);
  if (ok) ok = memcmp(rh.magic, TRS_MAGIC, 4) == 0 &&
               rh.len == h.len && rh.hash == h.hash;
  uint32_t hh = 2166136261u;
  size_t got = 0;
  uint8_t b[256];
  while (ok && got < len) {
    size_t take = len - got; if (take > sizeof(b)) take = sizeof(b);
    int rn = r.read(b, take);
    if (rn <= 0) break;                     /* 真机 File::read 返回 int，出错为 -1 */
    size_t n = (size_t)rn;
    for (size_t i = 0; i < n; i++) { hh ^= b[i]; hh *= 16777619u; }
    got += n;
  }
  r.close();
  return ok && got == len && hh == h.hash;
}

/* 读 path，校验头与内容；成功时 csv 为 malloc 的 '\0' 结尾缓冲 */
static bool fs_read_checked(const char* path, char*& csv, size_t& len) {
  csv = nullptr; len = 0;
  if (!s_fs || !s_fs->exists(path)) return false;
  File f = s_fs->open(path, "r");
  if (!f) return false;
  TrsHdr h;
  bool ok = f.read((uint8_t*)&h, sizeof(h)) == sizeof(h);
  if (ok) ok = memcmp(h.magic, TRS_MAGIC, 4) == 0 && h.len <= STATIONS_FS_CAP;
  char* buf = nullptr;
  size_t got = 0;
  if (ok) {
    buf = (char*)big_alloc((size_t)h.len + 1);
    if (!buf) ok = false;
    else {
      int rn = f.read((uint8_t*)buf, h.len);
      got = (rn > 0) ? (size_t)rn : 0;
      buf[got] = '\0';
      ok = (got == h.len) && (fnv1a(buf, got) == h.hash);
    }
  }
  f.close();
  if (!ok) { if (buf) free(buf); return false; }
  csv = buf; len = got;
  return true;
}

/* 原子保存：tmp 写+校验 → 删旧 → rename → 正式文件再校验 */
static bool fs_save(const char* csv, size_t len) {
  if (!s_fs) return false;
  if (!fs_write_checked(STATIONS_FILE_TMP, csv, len)) {
    s_fs->remove(STATIONS_FILE_TMP);
    return false;
  }
  if (s_fs->exists(STATIONS_FILE)) s_fs->remove(STATIONS_FILE);
  if (!s_fs->rename(STATIONS_FILE_TMP, STATIONS_FILE)) {
    /* 个别 FS 的 rename 不覆盖已有文件时，直接重写正式文件兜底 */
    return fs_write_checked(STATIONS_FILE, csv, len);
  }
  char* chk = nullptr; size_t cl = 0;
  bool ok = fs_read_checked(STATIONS_FILE, chk, cl);
  if (ok) ok = (cl == len && memcmp(chk, csv, len) == 0);
  if (chk) free(chk);
  return ok;
}

/* ---------------- NVS：只用于「旧数据迁移」与「无 FS 分区时降级」 ---------------- */
static bool nvs_save(const char* csv, size_t len) {
  if (len > STATIONS_FALLBACK_CAP) return false;
  Preferences p;
  if (!p.begin("tristations", false)) return false;
  /* ★ 先整命名空间清空 ★
   * 旧版失败时留下「旧块数 + 部分新块」，重启读到混合内容。
   * 现在要么全写成功，要么命名空间是空的（nvs_load 的 isKey 会返回
   * false → 回退默认，绝不会读出乱码）。 */
  p.clear();
  size_t n = (len + STATIONS_NVS_CHUNK - 1) / STATIONS_NVS_CHUNK;
  if (n > STATIONS_NVS_MAX_CHUNKS) { p.end(); return false; }
  static char key[12];
  static char chunk[STATIONS_NVS_CHUNK + 1];
  for (size_t i = 0; i < n; i++) {
    size_t off = i * STATIONS_NVS_CHUNK;
    size_t take = len - off;
    if (take > STATIONS_NVS_CHUNK) take = STATIONS_NVS_CHUNK;
    memcpy(chunk, csv + off, take);
    chunk[take] = '\0';
    snprintf(key, sizeof(key), "csv%u", (unsigned)i);
    if (p.putString(key, chunk) == 0) { p.clear(); p.end(); return false; }
  }
  p.putUInt("csvlen", (uint32_t)len);
  p.putUChar("csvn", (uint8_t)n);
  p.end();
  return true;
}

static bool nvs_load(char*& csv, size_t& len) {
  csv = nullptr; len = 0;
  Preferences p;
  if (!p.begin("tristations", true)) return false;
  if (!p.isKey("csvn")) { p.end(); return false; }   /* 区分「没存过」与「清空成 0 台」 */
  uint32_t l = p.getUInt("csvlen", 0);
  uint8_t  n = p.getUChar("csvn", 0);
  if (l > STATIONS_NVS_CAP || n > STATIONS_NVS_MAX_CHUNKS ||
      l > (uint32_t)n * STATIONS_NVS_CHUNK) { p.end(); return false; }
  char* buf = (char*)big_alloc((size_t)l + 1);
  if (!buf) { p.end(); return false; }
  size_t off = 0;
  static char key[12];
  for (uint8_t i = 0; i < n && off < l; i++) {
    snprintf(key, sizeof(key), "csv%u", (unsigned)i);
    String part = p.getString(key, "");
    size_t take = part.length();
    if (off + take > l) take = l - off;
    memcpy(buf + off, part.c_str(), take);
    off += take;
  }
  buf[off] = '\0';
  p.end();
  csv = buf; len = off;
  return true;
}

static void nvs_drop() {
  Preferences p;
  if (p.begin("tristations", false)) { p.clear(); p.end(); }
}

/* ---------------- 统一存取 ---------------- */
static bool persist_save(const char* csv, size_t len) {
  return s_fs ? fs_save(csv, len) : nvs_save(csv, len);
}

/* 写完后立刻回读，逐字节比对 —— WEB 显示「重启保留」的当场凭据 */
static bool persist_readback(const String& norm) {
  char* c = nullptr; size_t l = 0;
  bool ok = s_fs ? fs_read_checked(STATIONS_FILE, c, l) : nvs_load(c, l);
  if (!ok) { if (c) free(c); return false; }
  bool same = (l == norm.length() && memcmp(c, norm.c_str(), l) == 0);
  free(c);
  return same;
}

/* ---------------- 对外 API ---------------- */
bool stations_last_saved()    { return s_lastSaved; }
bool stations_last_verified() { return s_lastVerified; }
const char* stations_storage_name() { return s_storage; }
const char* stations_persist_path() { return s_fs ? STATIONS_FILE : ""; }

/* external=true  = 用户从 WEB 导入的 CSV，按 30K 文件硬限卡；
 * external=false = 内部单台增/删/清除，输入是「当前列表 + 一行」，
 *   规范化后可能已略超 30K（例如恰好 30K 导入时是 30744 B）。
 *   若也套 30K 输入限制，用户导入完就无法再加台了 —— 内部操作
 *   只按介质容量判断，不再重复套文件上限。 */
static bool commit(const char* csv, size_t len, char* report, size_t rlen,
                   bool external) {
  size_t inCap = external ? STATIONS_CSV_MAX : STATIONS_FS_CAP;
  if (len > inCap) {
    if (external)
      snprintf(report, rlen,
               "失败：%u 字节超过 30K（%u 字节）上限；台数不受限制，请精简 URL 或拆分文件",
               (unsigned)len, (unsigned)inCap);
    else
      snprintf(report, rlen,
               "失败：%u 字节超过当前介质容量 %u 字节，请先导出备份并精简列表",
               (unsigned)len, (unsigned)inCap);
    return false;
  }
  Parsed p;
  if (!parse_csv(csv, len, p)) {
    snprintf(report, rlen, "失败：内存不足，无法解析 %u 字节 CSV", (unsigned)len);
    return false;
  }
  /* 规范化会加表头 / 引号转义，可能比原文件多几十字节。
   * 硬限只卡「导入文件 <=30K」；这里确保不超过当前介质的容量。 */
  String norm = build_csv(p.list, p.n);
  size_t cap = s_fs ? STATIONS_FS_CAP : STATIONS_FALLBACK_CAP;
  if (norm.length() > cap) {
    free_parsed(p);
    snprintf(report, rlen, "失败：规范化后 %u 字节超出 %s 容量 %u 字节",
             (unsigned)norm.length(), s_storage, (unsigned)cap);
    return false;
  }
  replace_view(p);
  s_lastSaved    = persist_save(norm.c_str(), norm.length());
  s_lastVerified = s_lastSaved && persist_readback(norm);

  if (s_lastSaved && s_lastVerified) {
    snprintf(report, rlen,
             "成功：%u 台 · 文件 %u/%u 字节 · 已存 %s%s · 回读校验通过 · 重启保留",
             (unsigned)station_count, (unsigned)len, (unsigned)inCap,
             s_storage, s_fs ? STATIONS_FILE : "（降级）");
  } else if (s_lastSaved) {
    snprintf(report, rlen,
             "警告：%u 台已写入 %s，但回读内容不一致；建议重新导入一次",
             (unsigned)station_count, s_storage);
  } else {
    snprintf(report, rlen,
             "警告：%u 台已生效（内存），但 %s 写入失败 · ★重启会丢失★",
             (unsigned)station_count, s_storage);
  }
  if (p.skipped) {
    char extra[64];
    snprintf(extra, sizeof(extra), " · 忽略 %u 行（无 URL / 空行 / 注释）",
             (unsigned)p.skipped);
    if (strlen(report) + strlen(extra) < rlen) strcat(report, extra);
  }
  if (!s_fs) {
    const char* hint = " · 当前分区无文件系统，容量仅 12K；建议换带 SPIFFS/FATFS 的分区方案";
    if (strlen(report) + strlen(hint) < rlen) strcat(report, hint);
  }
  return true;
}

bool stations_import_csv(const char* csv, size_t len, char* report, size_t rlen) {
  return commit(csv, len, report, rlen, true);
}

bool stations_add(const char* name, const char* url, char* report, size_t rlen) {
  if (!url || !url[0]) { snprintf(report, rlen, "失败：URL 不能为空"); return false; }
  String cur = build_csv(s_list, station_count);   /* 含表头，导入会自动跳过 */
  csv_field(cur, name ? name : "");
  cur += ",";
  csv_field(cur, url);
  cur += "\r\n";
  return commit(cur.c_str(), cur.length(), report, rlen, false);
}

bool stations_remove(uint16_t idx1, char* report, size_t rlen) {
  if (idx1 < 1 || idx1 > station_count) {
    snprintf(report, rlen, "失败：序号 %u 不存在（当前 %u 台）",
             (unsigned)idx1, (unsigned)station_count);
    return false;
  }
  String out = "name,url\r\n";
  for (uint16_t i = 0; i < station_count; i++) {
    if (i == idx1 - 1) continue;
    csv_field(out, s_list[i].name);
    out += ",";
    csv_field(out, s_list[i].url);
    out += "\r\n";
  }
  return commit(out.c_str(), out.length(), report, rlen, false);
}

bool stations_clear(char* report, size_t rlen) {
  /* 空 CSV 也会写成文件，所以重启不会又冒出默认清单 */
  String empty = "name,url\r\n";
  return commit(empty.c_str(), empty.length(), report, rlen, false);
}

void stations_init() {
  /* ★ 每次载入先回到「干净初始态」★
   * s_initialized 是 static，若重复调用（PC 重启模拟 / 文件损坏后重初始化）
   * 不清零，下面的「回退默认清单」会被跳过，保留上一次的旧列表，
   * 损坏文件也就不会被安全兜底。同时释放旧视图，避免重复载入泄漏。 */
  s_initialized = false;
  if (s_pool) { free(s_pool); s_pool = nullptr; }
  if (s_list) { free(s_list); s_list = nullptr; }
  station_list = nullptr;
  station_count = 0;

  fs_probe();

  char* csv = nullptr;
  size_t len = 0;
  bool loaded = fs_read_checked(STATIONS_FILE, csv, len);

  /* 上次写到 .tmp 后、rename 前断电 → 正式文件缺失但 tmp 完整，直接恢复 */
  if (!loaded && s_fs && fs_read_checked(STATIONS_FILE_TMP, csv, len)) {
    if (s_fs->exists(STATIONS_FILE)) s_fs->remove(STATIONS_FILE);
    s_fs->rename(STATIONS_FILE_TMP, STATIONS_FILE);
    loaded = true;
    Serial.println("[NET] 从 .tmp 恢复上次未完成的写入");
  }

  if (loaded) {
    Parsed p;
    if (parse_csv(csv, len, p)) replace_view(p); else free_parsed(p);
    free(csv);
  } else {
    /* ★ 旧固件 NVS 数据迁移 ★
     * 用户之前导入过的列表不能因为换介质就丢。读到后写进文件，
     * 只有写成功才清掉 NVS，避免两头都空。 */
    if (nvs_load(csv, len)) {
      Parsed p;
      if (parse_csv(csv, len, p)) {
        replace_view(p);
        String norm = build_csv(s_list, station_count);
        if (s_fs && fs_save(norm.c_str(), norm.length())) {
          nvs_drop();
          Serial.printf("[NET] 旧 NVS 节目表已迁移到 %s（%u 台）\n",
                        STATIONS_FILE, (unsigned)station_count);
        } else {
          Serial.println("[NET] 旧 NVS 数据保留（文件写入失败，下次开机再试）");
        }
      } else free_parsed(p);
      free(csv);
    }
  }

  if (!s_initialized) {
    /* 从未存过 → 默认 48 台（§8.57，不写盘，等用户第一次改动才落盘）。
     * 注意：用户一键清除后文件里存的是「0 台」，s_initialized 已是 true。 */
    Parsed p;
    if (parse_csv(DEFAULT_CSV, sizeof(DEFAULT_CSV) - 1, p)) replace_view(p);
  }
  Serial.printf("[NET] 节目表 %u 台 · %u/%u 字节 · 介质 %s（30K 上限，台数不限）\n",
                (unsigned)station_count, (unsigned)stations_csv_bytes(),
                (unsigned)STATIONS_CSV_MAX, s_storage);
}
