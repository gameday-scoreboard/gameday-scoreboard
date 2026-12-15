// Shared storage (components/storage): the folder names features may use,
// the check that keeps a failed mount from formatting an area with files in
// it, and the Waveshare flash map that holds the area
// (firmware/partitions-waveshare.csv).
//
// The map's expected offsets are the table read back from a Waveshare panel
// on the new map (12/14) and, for otadata, phy_init and nvs, from today's
// release map: nvs has to stay exactly where every earlier build put it, or
// an owner's settings are lost on the move.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "storage_path.h"

using namespace esphome::storage;

static int checks = 0, failures = 0;

static void check(bool ok, const std::string &what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what.c_str());
  }
}

static void names() {
  const char *good[] = {"media", "logos", "backups", "a", "logo_cache", "x-2", "0", "abcdefghijklmnopqrstuvwx"};
  for (const char *n : good)
    check(feature_name_ok(n), std::string("good name refused: ") + n);
  const char *bad[] = {"",       "..",     ".",      "a/b",        "/media", "Media",    "media ", "-x",
                       "a.b",    "me\\dia", "\xc3\xa9", "abcdefghijklmnopqrstuvwxy" /* 25 */};
  for (const char *n : bad)
    check(!feature_name_ok(n), std::string("bad name taken: ") + n);
  check(!feature_name_ok(nullptr), "null name taken");
}

static void paths() {
  char out[32];
  check(folder_path("/storage", "media", out, sizeof(out)) && std::strcmp(out, "/storage/media") == 0,
        "media's folder is /storage/media");
  // "/storage/media" is 14 characters: 15 bytes fit it, 14 don't.
  char exact[15];
  check(folder_path("/storage", "media", exact, sizeof(exact)) && std::strcmp(exact, "/storage/media") == 0,
        "a buffer of exactly 15 bytes fits /storage/media");
  char short_[14];
  std::memset(short_, 'x', sizeof(short_));
  check(!folder_path("/storage", "media", short_, sizeof(short_)) && short_[0] == '\0',
        "a 14-byte buffer is refused and left empty");
  std::memset(out, 'x', sizeof(out));
  check(!folder_path("/storage", "../nvs", out, sizeof(out)) && out[0] == '\0', "a climbing name leaves out empty");
  check(!folder_path(nullptr, "media", out, sizeof(out)) && out[0] == '\0', "no root");
  check(!folder_path("/storage", "media", nullptr, 10), "no buffer");
  check(!folder_path("/storage", "media", out, 0), "a zero-length buffer");
  // The longest name allowed fits the buffer size the header suggests.
  char longest[sizeof("/storage/") + kMaxFeatureName];
  check(folder_path("/storage", "abcdefghijklmnopqrstuvwx", longest, sizeof(longest)),
        "the longest name fits /storage/ plus kMaxFeatureName plus the terminator");
}

// LittleFS's SPEC.md: a superblock block starts with a 32-bit revision
// count, then the name tag, then the 8 bytes "littlefs", always at offset 8.
static void magic() {
  unsigned char block[32];
  std::memset(block, 0xff, sizeof(block));  // erased flash
  check(!has_littlefs_magic(block, sizeof(block)), "an erased block is blank");
  const unsigned char rev_and_tag[8] = {0x03, 0x00, 0x00, 0x00, 0xf0, 0x0f, 0xff, 0xf7};
  std::memcpy(block, rev_and_tag, 8);
  std::memcpy(block + 8, "littlefs", 8);
  check(has_littlefs_magic(block, sizeof(block)), "a superblock is a file system");
  check(has_littlefs_magic(block, 16), "16 bytes are enough to tell");
  check(!has_littlefs_magic(block, 15), "15 bytes aren't");
  check(!has_littlefs_magic(nullptr, 16), "no bytes");
  block[15] = 'X';
  check(!has_littlefs_magic(block, sizeof(block)), "\"littlefX\" isn't the name");
  // The name anywhere but offset 8 (an old app's bytes that happen to hold it).
  unsigned char shifted[32];
  std::memset(shifted, 0, sizeof(shifted));
  std::memcpy(shifted + 4, "littlefs", 8);
  check(!has_littlefs_magic(shifted, sizeof(shifted)), "the name at offset 4 doesn't count");
  std::memset(shifted, 0, sizeof(shifted));
  std::memcpy(shifted + 9, "littlefs", 8);
  check(!has_littlefs_magic(shifted, sizeof(shifted)), "the name at offset 9 doesn't count");
}

struct Row {
  std::string name, type, subtype;
  unsigned long offset, size;
};

static std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r");
  const size_t b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static std::vector<Row> read_map(const char *path) {
  std::vector<Row> rows;
  std::ifstream in(path);
  std::string line;
  while (std::getline(in, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#')
      continue;
    std::stringstream ss(line);
    std::string f[5];
    for (auto &x : f) {
      std::getline(ss, x, ',');
      x = trim(x);
    }
    rows.push_back({f[0], f[1], f[2], std::strtoul(f[3].c_str(), nullptr, 0), std::strtoul(f[4].c_str(), nullptr, 0)});
  }
  return rows;
}

static const Row *find(const std::vector<Row> &rows, const char *name) {
  for (const auto &r : rows)
    if (r.name == name)
      return &r;
  return nullptr;
}

static void expect(const std::vector<Row> &rows, const char *name, const char *type, const char *subtype,
                   unsigned long offset, unsigned long size) {
  const Row *r = find(rows, name);
  char what[160];
  std::snprintf(what, sizeof(what), "%s is %s/%s at 0x%lx, 0x%lx bytes", name, type, subtype, offset, size);
  check(r != nullptr && r->type == type && r->subtype == subtype && r->offset == offset && r->size == size, what);
}

static void waveshare_map() {
  const auto rows = read_map("../firmware/partitions-waveshare.csv");
  check(rows.size() == 6, "the Waveshare map has six partitions");
  // Where today's map has them (ESPHome's default 32 MB table).
  expect(rows, "otadata", "data", "ota", 0x9000, 0x2000);
  expect(rows, "phy_init", "data", "phy", 0xb000, 0x1000);
  expect(rows, "nvs", "data", "nvs", 0x1f90000, 448 * 1024);
  // The new part: 10 MB slots and the storage area between app1 and nvs.
  expect(rows, "app0", "app", "ota_0", 0x10000, 10 * 1024 * 1024);
  expect(rows, "app1", "app", "ota_1", 0xa10000, 10 * 1024 * 1024);
  expect(rows, "storage", "data", "littlefs", 0x1410000, 0xb80000);
  // One LittleFS area: the component mounts the first one it finds.
  int littlefs = 0;
  for (const auto &r : rows)
    littlefs += r.subtype == "littlefs";
  check(littlefs == 1, "exactly one littlefs partition");
  // No gaps or overlaps from the first app to the end of the 32 MB chip, and
  // app slots on 64 KB boundaries (ESP-IDF refuses others).
  unsigned long at = 0x10000;
  for (const char *n : {"app0", "app1", "storage", "nvs"}) {
    const Row *r = find(rows, n);
    if (r == nullptr)
      continue;
    check(r->offset == at, std::string(n) + " starts where the one before it ends");
    at = r->offset + r->size;
  }
  check(at == 32ul * 1024 * 1024, "the map ends at 32 MB");
  for (const char *n : {"app0", "app1"}) {
    const Row *r = find(rows, n);
    check(r != nullptr && r->offset % 0x10000 == 0, std::string(n) + " on a 64 KB boundary");
  }
}

int main() {
  names();
  paths();
  magic();
  waveshare_map();
  std::printf("test_storage: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
