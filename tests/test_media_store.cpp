// Host tests for the media library's store (components/gameday/media_store.cpp)
// on a folder of this computer, its names and room rules (media_lib.h), and
// the upload check with the library's limits (picture.h). Build with `make`
// in tests/. Frame counts and sizes of the fixtures were read with Pillow.
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "media_lib.h"
#include "media_store.h"
#include "picture.h"

using namespace espn;
using esphome::gameday::MediaStore;
using esphome::gameday::file_send_end;
using esphome::gameday::FileSendEnd;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

static std::vector<uint8_t> load(const char *name) {
  std::ifstream f(std::string("fixtures/pictures/") + name, std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (d.empty())
    printf("FAIL missing fixture %s\n", name);
  return d;
}

// The storage area's size and used bytes, as the test sets them, and how
// many times the store read them (on the panel each read walks the area).
static const size_t kArea = 11776u * 1024u;
static size_t g_used = 0;
static bool g_space_reads = true;
static int g_space_calls = 0;
static bool area_space(size_t &total, size_t &used) {
  g_space_calls++;
  total = g_space_reads ? kArea : 0;
  used = g_space_reads ? g_used : 0;
  return g_space_reads;
}
static int g_png_checks = 0;
static bool g_png_ok = true;
static bool png_check(const uint8_t *, size_t, uint32_t, uint32_t) {
  g_png_checks++;
  return g_png_ok;
}

static std::string g_dir;

static void wipe_dir() {
  DIR *d = opendir(g_dir.c_str());
  if (d == nullptr)
    return;
  while (dirent *e = readdir(d)) {
    if (e->d_name[0] == '.')
      continue;
    unlink((g_dir + "/" + e->d_name).c_str());
  }
  closedir(d);
}

static int files_in_dir() {
  int n = 0;
  DIR *d = opendir(g_dir.c_str());
  while (dirent *e = readdir(d))
    if (e->d_name[0] != '.')
      n++;
  closedir(d);
  return n;
}

static bool exists(const std::string &name) {
  struct stat st;
  return stat((g_dir + "/" + name).c_str(), &st) == 0;
}

// An upload in pieces of `piece` bytes, as the web server hands them over.
static std::string upload(MediaStore &s, const std::vector<uint8_t> &d, const char *name, uint32_t &id,
                          size_t piece = 1000, size_t send = SIZE_MAX) {
  s.begin(d.size());
  const size_t n = send < d.size() ? send : d.size();
  for (size_t at = 0; at < n; at += piece)
    s.append(d.data() + at, (n - at) < piece ? n - at : piece);
  char err[128];
  const bool kept = s.commit(name, id, err, sizeof(err));
  CHECK(kept == (err[0] == '\0'));
  return err;
}

struct Listed {
  std::vector<LibItem> items;
};
static void collect(void *ctx, const LibItem &it) { static_cast<Listed *>(ctx)->items.push_back(it); }
static std::vector<LibItem> listed(const MediaStore &s) {
  Listed l;
  s.each(collect, &l);
  return l.items;
}

struct Sink {
  std::vector<uint8_t> got;
  int calls{0};
  int stop_after{-1};
};
static bool sink(void *ctx, const uint8_t *data, size_t len) {
  Sink *k = static_cast<Sink *>(ctx);
  if (k->stop_after >= 0 && k->calls >= k->stop_after)
    return false;
  k->calls++;
  k->got.insert(k->got.end(), data, data + len);
  return true;
}

// A sink that stands for the web server's send_chunk (media_http.cpp): it
// records a failed send to the client the way FileOut does.
struct ClientSink {
  size_t sent{0};
  bool send_failed{false};
  int fail_at{-1};  // the call whose send fails, counted from 0
  int calls{0};
};
static bool client_sink(void *ctx, const uint8_t *, size_t len) {
  ClientSink *c = static_cast<ClientSink *>(ctx);
  if (c->calls++ == c->fail_at) {
    c->send_failed = true;
    return false;
  }
  c->sent += len;
  return true;
}

static void test_names() {
  LibItem it;
  lib_set_name(it, "Fireworks");
  CHECK(std::strcmp(it.name, "Fireworks") == 0);
  // Quotes, backslashes and control characters go; the JSON list never needs escaping.
  lib_set_name(it, "Go \"team\"\\\n!");
  CHECK(std::strcmp(it.name, "Go team!") == 0);
  // Cut to 31 bytes and the terminating zero.
  lib_set_name(it, "abcdefghijklmnopqrstuvwxyz0123456789");
  CHECK(std::strcmp(it.name, "abcdefghijklmnopqrstuvwxyz01234") == 0);
  // A two-byte letter that would be cut in half goes whole: 30 letters, then "é".
  lib_set_name(it, "abcdefghijklmnopqrstuvwxyz0123\xC3\xA9");
  CHECK(std::strcmp(it.name, "abcdefghijklmnopqrstuvwxyz0123") == 0);
  // One that fits stays.
  lib_set_name(it, "Caf\xC3\xA9");
  CHECK(std::strcmp(it.name, "Caf\xC3\xA9") == 0);
  // Broken UTF-8 goes: a stray continuation byte, a lead byte with no
  // follower, an overlong form and a byte no UTF-8 uses. The letters around stay.
  lib_set_name(it, "a\x80" "b\xC3" "c\xC0\xAF" "d\xFF" "e\xE2\x82" "f\xF0\x9F\x8F\x88");
  CHECK(std::strcmp(it.name, "abcdef\xF0\x9F\x8F\x88") == 0);
  // A four-byte letter that would be cut goes whole: 28 letters, then one.
  lib_set_name(it, "abcdefghijklmnopqrstuvwxyz01\xF0\x9F\x8F\x88");
  CHECK(std::strcmp(it.name, "abcdefghijklmnopqrstuvwxyz01") == 0);
  // Nothing left: a plain name.
  lib_set_name(it, "\"\"");
  CHECK(std::strcmp(it.name, "Picture") == 0);
  lib_set_name(it, nullptr);
  CHECK(std::strcmp(it.name, "Picture") == 0);
}

static void test_fits() {
  // A 75 KB GIF takes 19 blocks plus 2: 86,016 bytes, and 64 KB stays free.
  CHECK(lib_fits(75 * 1024, 86016 + 65536));
  CHECK(!lib_fits(75 * 1024, 86016 + 65535));
  CHECK(!lib_fits(1, 0));
  // The 11.5 MiB area takes a 1 MB file with room to spare.
  CHECK(lib_fits(kLibMaxBytes, 11776u * 1024u));
}

// LittleFS's blocks for a file, counted by hand. Block 0 holds 4,096
// bytes; block k after it gives up 4 bytes for each pointer it keeps,
// 1 + (the times k divides by 2): blocks 1 and 3 hold 4,092, block 2 holds
// 4,088, block 4 holds 4,084. n blocks hold 4,096n - 4(2(n - 1) - ones in
// the binary of n - 1).
static void test_file_bytes() {
  CHECK(lib_file_bytes(0) == 0);
  CHECK(lib_file_bytes(512) == 0);  // kept in the folder's metadata
  CHECK(lib_file_bytes(513) == 4096);
  CHECK(lib_file_bytes(4096) == 4096);
  CHECK(lib_file_bytes(4097) == 8192);
  CHECK(lib_file_bytes(8188) == 8192);  // 4,096 + 4,092
  CHECK(lib_file_bytes(8189) == 12288);
  CHECK(lib_file_bytes(12276) == 12288);  // + 4,088
  CHECK(lib_file_bytes(12277) == 16384);
  // 75 KB: 19 blocks hold 77,824 - 4(36 - 2) = 77,688; 18 hold 73,728 - 4(34 - 2) = 73,600.
  CHECK(lib_file_bytes(75 * 1024) == 19 * 4096);
  // 1 MB: 257 blocks hold 1,052,672 - 4(512 - 1) = 1,050,628; 256 hold 1,048,576 - 4(510 - 8) = 1,046,568.
  CHECK(lib_file_bytes(kLibMaxBytes) == 257 * 4096);
}

// The store reads the area's space once, at setup, and keeps it: saves and
// deletes move the figure by their files' blocks (test_file_bytes) and 256
// bytes a picture for the folder's metadata, and a list or an upload never
// reads it again.
static void test_space_kept() {
  const auto at = [](size_t blocks, size_t pictures) { return blocks * 4096 + pictures * 256; };
  wipe_dir();
  g_used = 10 * 4096;  // other files in the area
  g_space_calls = 0;
  MediaStore s;
  CHECK(s.setup(g_dir.c_str(), area_space, png_check));
  CHECK(g_space_calls == 1);
  size_t total = 0, used = 0;
  CHECK(s.space(total, used) && total == kArea && used == 10 * 4096);

  // noise.gif is 7,009 bytes: 2 blocks. box_d3.gif is 640: 1. box_d2.gif
  // (472) and still.gif (150) stay in the folder's metadata, as does an
  // index of up to 8 pictures (16 + 60 x 8 = 496 bytes).
  std::vector<uint8_t> noise = load("noise.gif"), d3 = load("box_d3.gif"), d2 = load("box_d2.gif"),
                       still = load("still.gif");
  CHECK(noise.size() == 7009 && d3.size() == 640 && d2.size() == 472 && still.size() == 150);
  uint32_t in = 0, i3 = 0, i2 = 0, id = 0;
  CHECK(upload(s, noise, "Noise", in) == "");
  CHECK(s.space(total, used) && used == at(12, 1));
  CHECK(upload(s, d3, "Three", i3) == "");
  CHECK(s.space(total, used) && used == at(13, 2));
  CHECK(upload(s, d2, "Two", i2) == "");
  CHECK(s.space(total, used) && used == at(13, 3));
  std::vector<uint32_t> stills;
  for (int i = 0; i < 5; i++) {
    CHECK(upload(s, still, "Still", id) == "");
    stills.push_back(id);
  }
  CHECK(s.count() == 8);
  CHECK(s.space(total, used) && used == at(13, 8));
  // The ninth picture makes the index 556 bytes: a block of its own.
  CHECK(upload(s, still, "Still", id) == "");
  stills.push_back(id);
  CHECK(s.space(total, used) && used == at(14, 9));
  // A rename changes no file's size.
  CHECK(s.rename(in, "Static"));
  CHECK(s.space(total, used) && used == at(14, 9));
  // Deleting noise.gif frees its 2 blocks, and the index of 8 is back in
  // the metadata.
  CHECK(s.remove(in));
  CHECK(s.space(total, used) && used == at(11, 8));
  // A refused upload (a file that isn't a picture) leaves it as it was.
  std::vector<uint8_t> text(5000, 'x');
  CHECK(upload(s, text, "Notes", id) == "Pictures can be PNG or GIF files.");
  CHECK(s.space(total, used) && used == at(11, 8));
  // Deleting the rest in one go leaves the area as the store found it.
  std::vector<uint32_t> rest = stills;
  rest.push_back(i3);
  rest.push_back(i2);
  CHECK(s.remove_many(rest.data(), (int) rest.size()) == 8);
  CHECK(s.count() == 0);
  CHECK(s.space(total, used) && total == kArea && used == 10 * 4096);
  // One read in all: setup's.
  CHECK(g_space_calls == 1);
  g_used = 0;
}

// Close to full, an upload reads the area afresh, so a kept figure that
// drifted low (LittleFS keeping folder metadata after deletes) can't let a
// file into a full area. With room to spare it never reads.
static void test_space_recheck() {
  wipe_dir();
  std::vector<uint8_t> noise = load("noise.gif");  // 7,009 bytes: 2 blocks
  // noise.gif may need 4 blocks (lib_fits): with the 64 KB reserve and the
  // 256 KB margin, under 336 KB free is close to full.
  CHECK(::espn::lib_need(noise.size()) == 16384);
  CHECK(::espn::lib_tight(noise.size(), 336 * 1024 - 1));
  CHECK(!::espn::lib_tight(noise.size(), 336 * 1024));
  g_used = kArea - 300 * 1024;
  g_space_calls = 0;
  MediaStore s;
  CHECK(s.setup(g_dir.c_str(), area_space, png_check));
  CHECK(g_space_calls == 1);
  size_t total = 0, used = 0;
  uint32_t a = 0, b = 0, c = 0, id = 0;

  // 300 KB free: close, so it reads again, finds the same and takes it.
  CHECK(upload(s, noise, "First", a) == "");
  CHECK(g_space_calls == 2);
  CHECK(s.space(total, used) && used == kArea - 300 * 1024 + 2 * 4096 + 256);

  // The area is fuller than the kept figure says: only 70 KB free. The
  // fresh read refuses the file, and the kept figure is now the read's.
  g_used = kArea - 70 * 1024;
  CHECK(upload(s, noise, "Second", id) == "The library has no room for that file. Delete a picture or two first.");
  CHECK(id == 0);
  CHECK(g_space_calls == 3);
  CHECK(s.count() == 1);
  CHECK(s.space(total, used) && used == kArea - 70 * 1024);

  // Something freed a megabyte: the next upload reads it and fits.
  g_used = kArea - 1024 * 1024;
  CHECK(upload(s, noise, "Third", b) == "");
  CHECK(g_space_calls == 4);
  CHECK(s.space(total, used) && used == kArea - 1024 * 1024 + 2 * 4096 + 256);

  // Room to spare: no read.
  CHECK(upload(s, noise, "Fourth", c) == "");
  CHECK(g_space_calls == 4);

  CHECK(s.count() == 3);
  uint32_t all[] = {a, b, c};
  CHECK(s.remove_many(all, 3) == 3);

  // Close to full and the fresh read fails: the kept figure decides, and a
  // failed read is never taken for a full area.
  g_used = kArea - 300 * 1024;
  MediaStore t;
  CHECK(t.setup(g_dir.c_str(), area_space, png_check));
  CHECK(g_space_calls == 5);
  g_space_reads = false;
  CHECK(upload(t, noise, "Fifth", id) == "");
  CHECK(g_space_calls == 6);
  g_space_reads = true;
  CHECK(t.space(total, used) && used == kArea - 300 * 1024 + 2 * 4096 + 256);
  CHECK(t.remove(id));

  // Rounds of uploads and deletes with no restart: LittleFS may keep the
  // folder metadata each delete took a share off for, so those shares count
  // as used in the near-full check until the next read. Under 336 KB free
  // is close for noise.gif; start 8 KB above it.
  const size_t room = 336 * 1024 + 8 * 1024;
  g_used = kArea - room;
  MediaStore u;
  CHECK(u.setup(g_dir.c_str(), area_space, png_check));
  CHECK(g_space_calls == 7);
  std::vector<uint8_t> still = load("still.gif");  // 150 bytes: no block
  for (int i = 0; i < 40; i++) {
    CHECK(upload(u, still, "Still", id) == "");
    CHECK(u.remove(id));
  }
  CHECK(g_space_calls == 7);  // still.gif needs less: never close
  CHECK(u.space(total, used) && used == kArea - room);
  // By the kept figure 344 KB is free, not close, but 40 deletes took
  // 10 KB of shares off: counted as used, it is close, so it reads. The
  // area shows the 10 KB LittleFS kept.
  g_used = kArea - room + 40 * 256;
  CHECK(upload(u, noise, "Rounds", id) == "");
  CHECK(g_space_calls == 8);
  CHECK(u.space(total, used) && used == kArea - room + 40 * 256 + 2 * 4096 + 256);
  CHECK(u.remove(id));
  g_used = 0;
}

static void test_check_limits() {
  // The picture card keeps its own limits; the library takes a bigger file.
  std::vector<uint8_t> big(70 * 1024, 0);
  std::memcpy(big.data(), "GIF89a", 6);
  CHECK(pic_check(big.data(), big.size()).error == "That file is too big; a picture can be up to 64 KB.");
  CHECK(pic_check(big.data(), big.size(), kLibMaxBytes, kLibMaxFrames).error == "That GIF file is damaged.");
  std::vector<uint8_t> huge(kLibMaxBytes + 1, 0);
  CHECK(pic_check(huge.data(), huge.size(), kLibMaxBytes, kLibMaxFrames).error ==
        "That file is too big; a picture can be up to 1024 KB.");
  // box_d2.gif has 4 frames: a limit of 3 refuses it, 4 takes it.
  std::vector<uint8_t> gif = load("box_d2.gif");
  CHECK(pic_check(gif.data(), gif.size(), kLibMaxBytes, 4).error.empty());
  CHECK(pic_check(gif.data(), gif.size(), kLibMaxBytes, 3).error ==
        "That GIF has too many frames; it can have up to 3.");
}

static void test_upload_list_send() {
  wipe_dir();
  MediaStore s;
  CHECK(s.setup(g_dir.c_str(), area_space, png_check));
  CHECK(s.ready());
  CHECK(s.count() == 0);
  const uint32_t v0 = s.version();

  std::vector<uint8_t> gif = load("box_d2.gif");
  uint32_t id = 0;
  CHECK(upload(s, gif, "Fireworks", id, 100) == "");
  CHECK(id != 0);
  CHECK(s.count() == 1);
  CHECK(s.version() != v0);
  LibItem it;
  CHECK(s.find(id, it));
  CHECK(std::strcmp(it.name, "Fireworks") == 0);
  CHECK(it.kind == (uint8_t) PicKind::GIF);
  CHECK(it.w == 128 && it.h == 64);
  CHECK(it.frames == 4);
  CHECK(it.bytes == gif.size());
  CHECK(it.rules == LIB_BETWEEN);  // a new picture takes turns between games
  CHECK(it.keep == 1);
  CHECK(!exists("upload.tmp"));
  char want[32];
  snprintf(want, sizeof(want), "%08x.gif", (unsigned) id);
  CHECK(exists(want));

  // A PNG is decoded once before it's kept.
  std::vector<uint8_t> png = load("blue.png");
  uint32_t pid = 0;
  g_png_checks = 0;
  CHECK(upload(s, png, "Blue", pid) == "");
  CHECK(g_png_checks == 1);
  CHECK(pid > id);
  CHECK(s.find(pid, it) && it.kind == (uint8_t) PicKind::PNG && it.w == 64 && it.h == 32);

  // The list in the order added.
  std::vector<LibItem> l = listed(s);
  CHECK(l.size() == 2);
  CHECK(l.size() == 2 && l[0].id == id && l[1].id == pid);

  // The file comes back byte for byte, in 4 KB pieces.
  std::vector<uint8_t> noise = load("noise.gif");
  uint32_t nid = 0;
  CHECK(upload(s, noise, "Noise", nid, 4096) == "");
  Sink k;
  CHECK(s.send(nid, sink, &k));
  CHECK(k.got == noise);
  CHECK(k.calls == (int) ((noise.size() + 4095) / 4096));
  // A sink that stops ends the send.
  Sink stop;
  stop.stop_after = 1;
  CHECK(!s.send(nid, sink, &stop));
  CHECK(stop.calls == 1);
  // No such picture.
  Sink none;
  CHECK(!s.send(12345, sink, &none));
  CHECK(none.calls == 0);
}

static void test_refusals() {
  wipe_dir();
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  uint32_t id = 99;

  // Not a picture: refused, and nothing is left behind.
  std::vector<uint8_t> text(500, 'x');
  CHECK(upload(s, text, "Notes", id) == "Pictures can be PNG or GIF files.");
  CHECK(id == 0);
  CHECK(s.count() == 0);
  CHECK(files_in_dir() == 0);

  // Too big for the library: refused before a byte is written.
  std::vector<uint8_t> huge(kLibMaxBytes + 1, 0);
  CHECK(upload(s, huge, "Huge", id) == "That file is too big; a picture can be up to 1024 KB.");
  CHECK(files_in_dir() == 0);

  // A body that broke off short of its length.
  std::vector<uint8_t> gif = load("box_d2.gif");
  CHECK(upload(s, gif, "Cut", id, 100, gif.size() / 2) == "The upload broke off. Try again.");
  CHECK(s.count() == 0);
  CHECK(files_in_dir() == 0);

  // No room left in the storage area (64 KB stays free for other things).
  {
    g_used = kArea - 64 * 1024;
    MediaStore full;
    full.setup(g_dir.c_str(), area_space, png_check);
    CHECK(upload(full, gif, "Full", id) == "The library has no room for that file. Delete a picture or two first.");
    CHECK(files_in_dir() == 0);
    g_used = 0;
  }

  // The free space couldn't be read: never taken for a full library, and
  // read again at the next upload.
  {
    g_space_reads = false;
    MediaStore unread;
    unread.setup(g_dir.c_str(), area_space, png_check);
    size_t total = 1, used = 1;
    CHECK(!unread.space(total, used) && total == 0 && used == 0);
    CHECK(upload(unread, gif, "Unread", id) == "The panel couldn't read its storage area. Try again.");
    CHECK(id == 0);
    CHECK(unread.count() == 0);
    CHECK(files_in_dir() == 0);
    g_space_reads = true;
    g_space_calls = 0;
    CHECK(upload(unread, gif, "Read", id) == "");
    CHECK(g_space_calls == 1);
    CHECK(unread.remove(id));
    unlink((g_dir + "/index.bin").c_str());  // the empty list it saved
  }

  // A damaged PNG.
  g_png_ok = false;
  std::vector<uint8_t> png = load("blue.png");
  CHECK(upload(s, png, "Broken", id) == "That PNG file is damaged.");
  g_png_ok = true;
  CHECK(files_in_dir() == 0);

  // Too wide for the panel.
  std::vector<uint8_t> wide = load("wide.gif");
  CHECK(upload(s, wide, "Wide", id) == pic_too_big_text());

  // A commit with no upload begun says the file was empty.
  char err[128];
  CHECK(!s.commit("Nothing", id, err, sizeof(err)));
  CHECK(std::strcmp(err, "That file is empty.") == 0);

  // The library keeps 200 pictures.
  std::vector<uint8_t> still = load("still.gif");
  int added = 0;
  for (int i = 0; i < kLibMax; i++)
    added += upload(s, still, "Still", id) == "" ? 1 : 0;
  CHECK(added == kLibMax);
  CHECK(upload(s, still, "One more", id) == "The library is full: it keeps 200 pictures. Delete one to add another.");
  CHECK(s.count() == kLibMax);
  CHECK(files_in_dir() == kLibMax + 1);  // and the index
}

static void test_rename_delete_restart() {
  wipe_dir();
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("box_d3.gif"), c = load("still.gif");
  uint32_t ia = 0, ib = 0, ic = 0;
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    upload(s, a, "A", ia);
    upload(s, b, "B", ib);
    upload(s, c, "C", ic);
    CHECK(s.rename(ib, "Birthday \"cake\""));
    CHECK(!s.rename(777, "Nobody"));
    CHECK(s.remove(ia));
    CHECK(!s.remove(ia));
    CHECK(s.count() == 2);
    char gone[32];
    snprintf(gone, sizeof(gone), "%08x.gif", (unsigned) ia);
    CHECK(!exists(gone));
  }
  // A restart reads the index back: names, order and what was deleted.
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    std::vector<LibItem> l = listed(s);
    CHECK(l.size() == 2);
    if (l.size() == 2) {
      CHECK(l[0].id == ib && std::strcmp(l[0].name, "Birthday cake") == 0);
      CHECK(l[1].id == ic && std::strcmp(l[1].name, "C") == 0);
    }
    // Ids are never reused: the next is past every one given out.
    uint32_t id = 0;
    upload(s, a, "A again", id);
    CHECK(id > ic);
  }
  // A file lost (a power cut between the file and the index) leaves the
  // list at the next start, and an upload a restart broke off is removed.
  {
    char path[64];
    snprintf(path, sizeof(path), "%s/%08x.gif", g_dir.c_str(), (unsigned) ib);
    unlink(path);
    FILE *f = fopen((g_dir + "/upload.tmp").c_str(), "wb");
    fputs("half", f);
    fclose(f);
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 2);
    LibItem it;
    CHECK(!s.find(ib, it));
    CHECK(s.find(ic, it));
    CHECK(!exists("upload.tmp"));
    // And that drop was saved.
    MediaStore again;
    again.setup(g_dir.c_str(), area_space, png_check);
    CHECK(again.count() == 2);
  }
  // A damaged index starts an empty list rather than a wrong one, and is
  // kept as index.bad with every picture file, through later restarts and
  // uploads too.
  {
    FILE *f = fopen((g_dir + "/index.bin").c_str(), "wb");
    fputs("not an index", f);
    fclose(f);
    CHECK(files_in_dir() == 3);
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 0);
    CHECK(exists("index.bad") && !exists("index.bin"));
    CHECK(files_in_dir() == 3);  // two pictures and index.bad
    uint32_t id = 0;
    std::vector<uint8_t> a = load("box_d2.gif");
    CHECK(upload(s, a, "New", id) == "");
    CHECK(files_in_dir() == 5);  // and the new picture with its index
  }
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 1);
    CHECK(files_in_dir() == 5);
  }
}

static void test_index_not_set_aside() {
  // An unread index that can't be set aside keeps the library off for that
  // start, so no save replaces it and no later start takes its pictures for
  // strays.
  wipe_dir();
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("box_d3.gif");
  uint32_t ia = 0, ib = 0;
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    upload(s, a, "A", ia);
    upload(s, b, "B", ib);
  }
  FILE *f = fopen((g_dir + "/index.bin").c_str(), "wb");
  fputs("not an index", f);
  fclose(f);
  // A folder that isn't empty where index.bad goes makes the rename fail.
  CHECK(mkdir((g_dir + "/index.bad").c_str(), 0755) == 0);
  FILE *g = fopen((g_dir + "/index.bad/x").c_str(), "wb");
  fclose(g);
  {
    MediaStore s;
    CHECK(!s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(!s.ready());
    uint32_t id = 0;
    CHECK(upload(s, a, "C", id) == "This panel has no room set aside for a picture library.");
  }
  unlink((g_dir + "/index.bad/x").c_str());
  rmdir((g_dir + "/index.bad").c_str());
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 0 && exists("index.bad"));
  }
  char fa[32], fb[32];
  snprintf(fa, sizeof(fa), "%08x.gif", (unsigned) ia);
  snprintf(fb, sizeof(fb), "%08x.gif", (unsigned) ib);
  CHECK(exists(fa) && exists(fb));
}

static void test_many_strays() {
  // Every stray goes, however many: each pass removes one after the folder
  // is closed.
  wipe_dir();
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    uint32_t id = 0;
    std::vector<uint8_t> a = load("box_d2.gif");
    upload(s, a, "A", id);
  }
  for (int i = 0; i < 30; i++) {
    char name[32];
    snprintf(name, sizeof(name), "/%08x.png", 0x100 + i);
    FILE *f = fopen((g_dir + name).c_str(), "wb");
    fputs("x", f);
    fclose(f);
  }
  CHECK(files_in_dir() == 32);
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  CHECK(s.count() == 1);
  CHECK(files_in_dir() == 2);
}

static void test_newer_index() {
  // An index a later release wrote (a newer version) is kept, not read, and
  // the pictures' files stay for that release.
  wipe_dir();
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("blue.png");
  uint32_t ia = 0, ib = 0;
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    upload(s, a, "A", ia);
    upload(s, b, "B", ib);
  }
  FILE *f = fopen((g_dir + "/index.bin").c_str(), "r+b");
  LibIndexHead head{};
  CHECK(fread(&head, sizeof(head), 1, f) == 1);
  head.version = kLibIndexVersion + 1;
  fseek(f, 0, SEEK_SET);
  fwrite(&head, sizeof(head), 1, f);
  fclose(f);
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  CHECK(s.count() == 0);
  char fa[32], fb[32];
  snprintf(fa, sizeof(fa), "%08x.gif", (unsigned) ia);
  snprintf(fb, sizeof(fb), "%08x.png", (unsigned) ib);
  CHECK(exists(fa) && exists(fb) && exists("index.bad"));
  // index.bad is the later release's file, byte for byte.
  FILE *g = fopen((g_dir + "/index.bad").c_str(), "rb");
  LibIndexHead kept{};
  CHECK(g != nullptr && fread(&kept, sizeof(kept), 1, g) == 1 && kept.version == kLibIndexVersion + 1 && kept.count == 2);
  if (g)
    fclose(g);
}


static LibItem item(uint32_t id, uint8_t rules) {
  LibItem it;
  it.id = id;
  it.rules = rules;
  return it;
}

static const LibNow kNoClock{};  // the clock not set yet

static LibNow on(uint8_t month, uint8_t day) {
  LibNow now;
  now.clock_ok = true;
  now.month = month;
  now.day = day;
  return now;
}

static LibItem dated(uint32_t id, uint8_t rules, uint8_t month, uint8_t day) {
  LibItem it = item(id, rules);
  it.month = month;
  it.day = day;
  return it;
}

static void test_turns() {
  // 10 and 13 take turns between games; 11 and 12 don't (rules for later).
  LibItem items[4] = {item(10, LIB_BETWEEN), item(11, LIB_WIN), item(12, LIB_PIN), item(13, LIB_BETWEEN)};
  CHECK(lib_next_turn(items, 4, 0, kNoClock) == 0);    // from the top
  CHECK(lib_next_turn(items, 4, 10, kNoClock) == 3);   // skips the two that don't take turns
  CHECK(lib_next_turn(items, 4, 13, kNoClock) == 0);   // round the end
  CHECK(lib_next_turn(items, 4, 11, kNoClock) == 3);   // after one that doesn't take turns
  CHECK(lib_next_turn(items, 4, 999, kNoClock) == 0);  // a picture since deleted: from the top
  CHECK(lib_next_turn(items, 1, 10, kNoClock) == 0);   // one alone comes round again
  CHECK(lib_next_turn(items + 1, 2, 0, kNoClock) == -1);  // none takes turns
  CHECK(lib_next_turn(items, 0, 0, kNoClock) == -1);
}

// After your team wins: the pictures with the rule on take the wins in turn,
// one a win, after the win's show.
static void test_win() {
  LibItem items[5] = {item(70, LIB_BETWEEN), item(71, LIB_WIN), item(72, LIB_WIN | LIB_BETWEEN), item(73, LIB_PIN),
                      item(74, LIB_WIN)};
  CHECK(lib_next_with(items, 5, 0, LIB_WIN) == 1);    // from the top
  CHECK(lib_next_with(items, 5, 71, LIB_WIN) == 2);   // one that takes turns between games too
  CHECK(lib_next_with(items, 5, 72, LIB_WIN) == 4);
  CHECK(lib_next_with(items, 5, 74, LIB_WIN) == 1);   // round the end
  CHECK(lib_next_with(items, 5, 70, LIB_WIN) == 1);   // after one without the rule
  CHECK(lib_next_with(items, 5, 999, LIB_WIN) == 1);  // the last one since deleted: from the top
  CHECK(lib_next_with(items + 1, 1, 71, LIB_WIN) == 0);  // one alone has every win
  CHECK(lib_next_with(items, 1, 0, LIB_WIN) == -1);      // none has the rule
  CHECK(lib_next_with(items, 0, 0, LIB_WIN) == -1);
  // A picture on Between games only never follows a win, and one on After
  // your team wins only takes no turn between games.
  CHECK(lib_next_turn(items + 1, 1, 0, kNoClock) == -1);

  using Step = LibWin::Step;
  LibWin w;
  CHECK(w.step(5000, false) == Step::WAIT);  // no win yet
  CHECK(!w.won(0, 1000));                    // a read with no game number
  CHECK(w.won(401547, 1000));
  CHECK(!w.won(401547, 1500));  // the same final read again
  CHECK(w.step(1000 + kLibWinAfterMs - 1, false) == Step::WAIT);  // the win's show starts first
  CHECK(w.step(1000 + kLibWinAfterMs, true) == Step::WAIT);       // and has the screen
  CHECK(w.step(60 * 1000, true) == Step::WAIT);
  CHECK(w.step(61 * 1000, false) == Step::SHOW);
  CHECK(w.step(62 * 1000, false) == Step::WAIT);  // once
  CHECK(!w.won(401547, 90 * 1000));               // its final drawn again later
  // The next game's win, with the screen busy past the limit: let go.
  CHECK(w.won(401548, 100 * 1000));
  const uint32_t due = 100 * 1000 + kLibWinAfterMs;
  CHECK(w.step(due + kLibWinGiveUpMs - 1, true) == Step::WAIT);
  CHECK(w.step(due + kLibWinGiveUpMs, true) == Step::DROP);
  CHECK(w.step(due + kLibWinGiveUpMs + 1, false) == Step::WAIT);
  // Past the limit with no tick in between (a picture in the owner's list
  // had the screen): the first tick finds it free, and the win is still let go.
  LibWin late;
  CHECK(late.won(9, 1000));
  CHECK(late.step(1000 + kLibWinAfterMs + kLibWinGiveUpMs + 5000, false) == Step::DROP);
  CHECK(late.step(1000 + kLibWinAfterMs + kLibWinGiveUpMs + 6000, false) == Step::WAIT);
  // Two favorites win before the first picture is up: a picture each, and
  // the second win's own show is waited for too.
  LibWin two;
  CHECK(two.won(11, 1000));
  CHECK(two.won(12, 3000));
  CHECK(!two.won(11, 3500) && two.pending == 2);  // the first one drawn again after the second
  CHECK(two.step(1000 + kLibWinAfterMs, false) == Step::WAIT);
  CHECK(two.step(3000 + kLibWinAfterMs, false) == Step::SHOW);
  CHECK(two.step(3000 + kLibWinAfterMs + 12000, false) == Step::SHOW);
  CHECK(two.step(3000 + kLibWinAfterMs + 24000, false) == Step::WAIT);
  // Each win has its own limit: one that waited 10 minutes behind a game is
  // let go when a second win comes, and only the second gets a picture.
  LibWin old;
  CHECK(old.won(11, 1000));
  for (uint32_t t = 10000; t <= 600000; t += 10000)
    CHECK(old.step(t, true) == Step::WAIT);
  CHECK(old.won(12, 601000));
  CHECK(old.step(605000, false) == Step::DROP && old.pending == 1);
  CHECK(old.step(605250, false) == Step::SHOW);
  CHECK(old.step(605500, false) == Step::WAIT);
  // A picture that didn't start to load: its win waits again and is tried
  // after kLibWinRetryMs, not every tick, and still only within its limit.
  LibWin again;
  CHECK(again.won(41, 1000));
  CHECK(again.step(5000, false) == Step::SHOW);
  again.put_back(5000);
  CHECK(again.pending == 1);
  CHECK(again.step(5250, false) == Step::WAIT);
  CHECK(again.step(5000 + kLibWinRetryMs - 1, false) == Step::WAIT);
  CHECK(again.step(5000 + kLibWinRetryMs, false) == Step::SHOW);
  again.put_back(5000 + kLibWinRetryMs);
  CHECK(again.step(1000 + kLibWinAfterMs + kLibWinGiveUpMs, false) == Step::DROP && again.pending == 0);
  // The dropped win's hold goes with it: a win weeks later, when the
  // clock's wrap would make that hold look ahead, has its picture on time.
  CHECK(!again.held);
  CHECK(again.won(42, 0x90000000u));
  CHECK(again.step(0x90000000u + kLibWinAfterMs, false) == Step::SHOW);
  // Put back ahead of a newer win, which keeps its place behind it.
  LibWin order;
  CHECK(order.won(51, 1000) && order.won(52, 2000));
  CHECK(order.step(6000, false) == Step::SHOW);
  order.put_back(6000, 1000);
  CHECK(order.pending == 2 && order.due[0] == 1000 + kLibWinAfterMs && order.due[1] == 2000 + kLibWinAfterMs);

  // Whose win it is. On the board of a followed team, that team's; with
  // both sides favorites, either's, in Live games by the winner being a
  // favorite; on a Live games board that follows no side, the winner being
  // a favorite decides. A tie is nobody's.
  CHECK(lib_win_ours(true, false, false, 3, false));
  CHECK(!lib_win_ours(true, false, false, -3, false));  // the followed team lost
  CHECK(!lib_win_ours(true, false, false, 0, false));
  CHECK(!lib_win_ours(false, false, false, 3, false));  // the game goes on, or was over already
  CHECK(lib_win_ours(true, false, true, -3, false));    // the other favorite won
  CHECK(!lib_win_ours(true, false, true, 0, false));
  CHECK(lib_win_ours(true, false, false, -3, true));  // Live games, Favorites take over: the other favorite won
  CHECK(lib_win_ours(true, true, false, 3, true));      // Live games: a favorite won, on either side
  CHECK(lib_win_ours(true, true, false, -3, true));
  CHECK(!lib_win_ours(true, true, false, 3, false));    // nobody's team
  CHECK(!lib_win_ours(true, true, false, 0, true));
  CHECK(!lib_win_ours(false, true, false, 3, true));
  // No more wait at once than kLibWinQueue.
  LibWin many;
  for (uint32_t e = 21; e <= 26; e++)
    CHECK(many.won(e, 1000));
  CHECK(many.pending == kLibWinQueue);
  // A final nobody saw (the screen dark, a page picked) is remembered and
  // brings no picture, nor when it is drawn again with the screen back on.
  LibWin dark;
  CHECK(!dark.won(31, 1000, false));
  CHECK(!dark.won(31, 2000, true) && dark.pending == 0);
  CHECK(dark.step(10 * 1000, false) == Step::WAIT);
  // A longer wait for the plain final, and the millisecond clock going round.
  LibWin r;
  CHECK(r.won(7, 0xFFFFF000u, true, 10 * 1000));
  CHECK(r.step(0xFFFFFFFFu, false) == Step::WAIT);
  CHECK(r.step(0xFFFFF000u + 10 * 1000, false) == Step::SHOW);
}

// A time of day: the pictures on a minute come up once each, in the list's
// order, and a new minute's are due once.
static void test_time() {
  auto timed = [](uint32_t id, uint8_t rules, uint16_t tod) {
    LibItem it = item(id, rules);
    it.tod = tod;
    return it;
  };
  // 5:00 PM is minute 1020, 7:30 AM is 450.
  LibItem items[5] = {timed(80, LIB_BETWEEN, 1020), timed(81, LIB_TIME, 1020), timed(82, LIB_TIME, 450),
                      timed(83, LIB_TIME | LIB_BETWEEN, 1020), timed(84, LIB_TIME, 0)};
  CHECK(lib_time_next(items, 5, 0, 1020) == 1);   // not 80: its time is kept, its rule is off
  CHECK(lib_time_next(items, 5, 81, 1020) == 3);  // the next one on the same minute
  CHECK(lib_time_next(items, 5, 83, 1020) == -1);  // and the minute is done: no going round
  CHECK(lib_time_next(items, 5, 0, 450) == 2);
  CHECK(lib_time_next(items, 5, 0, 0) == 4);       // midnight is a time
  CHECK(lib_time_next(items, 5, 0, 1021) == -1);
  CHECK(lib_time_next(items, 5, 999, 1020) == 1);  // the last one shown since deleted: from the top
  CHECK(lib_time_next(items, 0, 0, 1020) == -1);
  // It takes no turn between games by itself.
  CHECK(lib_next_turn(items + 1, 1, 0, on(3, 9)) == -1);

  // A day's number from the calendar: 1970-01-01 is day 0, and each
  // midnight adds one, over a month's end, a leap day and a new year.
  CHECK(lib_day_number(1970, 1, 1) == 0);
  CHECK(lib_day_number(1969, 12, 31) == -1);
  CHECK(lib_day_number(2000, 2, 29) == 11016 && lib_day_number(2000, 3, 1) == 11017);
  CHECK(lib_day_number(2026, 12, 31) == 20818 && lib_day_number(2027, 1, 1) == 20819);
  CHECK(lib_day_number(2027, 1, 31) == 20849 && lib_day_number(2027, 2, 1) == 20850);
  CHECK(lib_day_number(2028, 2, 29) == 21243 && lib_day_number(2028, 3, 1) == 21244);
  CHECK(lib_day_number(2100, 3, 1) == 47541);  // 2100 is no leap year

  using Do = LibTime::Do;
  // The minute `m` of 2026-12-24, and of the days after it.
  auto at = [](int m, int day = 0) { return (int32_t) ((20811 + day) * kLibMinutes + m); };
  // What a turn came to: the step and the picture's id, 0 for none.
  auto turn = [&](LibTime &t, int32_t now, bool free, const LibItem *list = nullptr, int n = 5) {
    const LibTime::Turn r = t.turn(list != nullptr ? list : items, n, now, free);
    return std::make_pair(r.what, r.index < 0 ? 0u : (list != nullptr ? list : items)[r.index].id);
  };
  auto is = [](std::pair<Do, uint32_t> r, Do what, uint32_t id) { return r.first == what && r.second == id; };

  // It starts at the minute the clock is first read: 7:30 AM's picture,
  // hours back, doesn't play at a start at 4:59 PM. At 5:00 PM the two on
  // that minute come up one after the other, once.
  LibTime t;
  CHECK(is(turn(t, at(1019), true), Do::NONE, 0));
  CHECK(is(turn(t, at(1020), true), Do::SHOW, 81));
  CHECK(is(turn(t, at(1020), false), Do::WAIT, 83));  // the first is up: the second waits for it
  CHECK(is(turn(t, at(1020), true), Do::SHOW, 83));
  CHECK(is(turn(t, at(1020), true), Do::NONE, 0));
  CHECK(is(turn(t, at(1021), true), Do::NONE, 0));
  // The same minute the next day plays again, and midnight's at midnight.
  CHECK(is(turn(t, at(1439), true), Do::NONE, 0));
  CHECK(is(turn(t, at(0, 1), true), Do::SHOW, 84));
  CHECK(is(turn(t, at(450, 1), true), Do::SHOW, 82));
  CHECK(is(turn(t, at(1020, 1), true), Do::SHOW, 81));

  // A busy screen at the minute's start is waited for: a final's few
  // seconds don't cost the picture its day. Still busy kLibTimeLate
  // minutes on, it is let go, and so is one that comes free only then.
  LibTime wait;
  CHECK(is(turn(wait, at(1019), true), Do::NONE, 0));
  CHECK(is(turn(wait, at(1020), false), Do::WAIT, 81));
  CHECK(is(turn(wait, at(1020), true), Do::SHOW, 81));  // ten seconds later, in the same minute
  CHECK(is(turn(wait, at(1024), false), Do::WAIT, 83));
  CHECK(is(turn(wait, at(1025), false), Do::LATE, 83));
  CHECK(is(turn(wait, at(1025), false), Do::NONE, 0));
  LibTime gone;
  CHECK(is(turn(gone, at(1019), true), Do::NONE, 0));
  CHECK(is(turn(gone, at(1024), false), Do::WAIT, 81));
  CHECK(is(turn(gone, at(1025), true), Do::LATE, 81));  // free, but five minutes on
  CHECK(is(turn(gone, at(1025), true), Do::LATE, 83));
  CHECK(is(turn(gone, at(1025), true), Do::NONE, 0));

  // Another picture over the screen from 4:59 PM to 5:02 PM, so the whole
  // of 5:00 PM goes by under it: its picture is still there when the
  // screen is free, and so is 5:01 PM's after it. Nothing is passed over.
  LibItem two[3] = {timed(90, LIB_TIME, 1020), timed(91, LIB_TIME, 1021), timed(92, LIB_TIME, 1030)};
  LibTime under;
  for (int m = 1019; m <= 1022; m++)
    CHECK(turn(under, at(m), false, two, 3).first == (m < 1020 ? Do::NONE : Do::WAIT));
  CHECK(is(turn(under, at(1022), true, two, 3), Do::SHOW, 90));
  CHECK(is(turn(under, at(1022), false, two, 3), Do::WAIT, 91));  // 90 is up for its ten seconds
  CHECK(is(turn(under, at(1022), true, two, 3), Do::SHOW, 91));
  CHECK(is(turn(under, at(1022), true, two, 3), Do::NONE, 0));
  // Covered for an hour, a row of the rotation at its longest: each is
  // let go when its five minutes are up, 5:10 PM's too.
  LibTime hour;
  CHECK(is(turn(hour, at(1019), false, two, 3), Do::NONE, 0));
  CHECK(is(turn(hour, at(1024), false, two, 3), Do::WAIT, 90));
  CHECK(is(turn(hour, at(1025), false, two, 3), Do::LATE, 90));
  CHECK(is(turn(hour, at(1025), false, two, 3), Do::WAIT, 91));
  CHECK(is(turn(hour, at(1026), false, two, 3), Do::LATE, 91));
  CHECK(is(turn(hour, at(1026), false, two, 3), Do::NONE, 0));
  CHECK(is(turn(hour, at(1034), false, two, 3), Do::WAIT, 92));
  CHECK(is(turn(hour, at(1035), false, two, 3), Do::LATE, 92));
  CHECK(is(turn(hour, at(1079), true, two, 3), Do::NONE, 0));

  // A picture whose file doesn't start to load is put back: the same one
  // is due again once a 5 s hold is over, with the screen not free until
  // then. Twelve tries in all (kLibTimeTries, a minute), then it waits a
  // day and the minute's next picture is tried.
  LibTime again;
  CHECK(is(turn(again, at(1019), true), Do::NONE, 0));
  CHECK(is(turn(again, at(1020), true), Do::SHOW, 81));
  CHECK(again.put_back(1000));
  CHECK(again.holding(1000) && again.holding(5999));
  CHECK(is(turn(again, at(1020), false), Do::WAIT, 81));
  CHECK(!again.holding(6000) && !again.holding(6001));
  CHECK(is(turn(again, at(1020), true), Do::SHOW, 81));
  for (int tries = 3; tries <= 12; tries++) {
    CHECK(again.put_back(6000));
    CHECK(is(turn(again, at(1020), true), Do::SHOW, 81));
  }
  CHECK(!again.put_back(70000));  // the twelfth didn't load either
  CHECK(!again.holding(70000));
  CHECK(is(turn(again, at(1021), true), Do::SHOW, 83));  // the other one on 5:00 PM, a minute on
  CHECK(is(turn(again, at(1021), true), Do::NONE, 0));
  // The next day it has its twelve again.
  CHECK(is(turn(again, at(1020, 1), true), Do::SHOW, 81));
  for (int tries = 2; tries <= 12; tries++) {
    CHECK(again.put_back(0));
    CHECK(is(turn(again, at(1020, 1), true), Do::SHOW, 81));
  }
  CHECK(!again.put_back(0));
  // A second picture on the minute has its own tries after the first loaded late.
  LibTime both;
  CHECK(is(turn(both, at(1019), true), Do::NONE, 0));
  CHECK(is(turn(both, at(1020), true), Do::SHOW, 81));
  for (int tries = 2; tries <= 12; tries++) {
    CHECK(both.put_back(0));
    CHECK(is(turn(both, at(1020), true), Do::SHOW, 81));
  }
  CHECK(is(turn(both, at(1020), true), Do::SHOW, 83));  // 81 loaded on its twelfth
  for (int tries = 2; tries <= 12; tries++) {
    CHECK(both.put_back(0));
    CHECK(is(turn(both, at(1020), true), Do::SHOW, 83));
  }
  CHECK(!both.put_back(0));
  // Put back with its minute nearly five old: let go at five like any other.
  LibTime slow;
  CHECK(is(turn(slow, at(1019), true), Do::NONE, 0));
  CHECK(is(turn(slow, at(1024), true), Do::SHOW, 81));
  CHECK(slow.put_back(0));
  CHECK(is(turn(slow, at(1024), false), Do::WAIT, 81));
  CHECK(is(turn(slow, at(1025), true), Do::LATE, 81));
  CHECK(is(turn(slow, at(1025), true), Do::LATE, 83));
  // The hold is counted over the millisecond clock's wrap.
  LibTime wrap;
  CHECK(is(turn(wrap, at(1020), true), Do::SHOW, 81));
  CHECK(wrap.put_back(0xFFFFF000u));  // 5,000 ms on is 0x388 past the wrap
  CHECK(wrap.holding(0xFFFFFFFFu) && wrap.holding(0x387u));
  CHECK(!wrap.holding(0x388u));
  CHECK(!wrap.holding(0xFFFFF000u));  // over is over: a later reading doesn't bring it back
  // A hold nobody asks about: the board got busy right after the put back and
  // stayed busy for weeks. The picture is let go at five minutes and takes
  // its hold along, so 0x90000000 ms on (27 days), where the old hold's time
  // would look ahead again, nothing is held.
  LibTime stale;
  CHECK(is(turn(stale, at(1020), true), Do::SHOW, 81));
  CHECK(stale.put_back(1000));
  CHECK(is(turn(stale, at(1021), false), Do::WAIT, 81));
  CHECK(is(turn(stale, at(1025), false), Do::LATE, 81));
  CHECK(!stale.holding(0x90000000u));
  // A clock that starts again lets go of it too.
  LibTime jump;
  CHECK(is(turn(jump, at(1020), true), Do::SHOW, 81));
  CHECK(jump.put_back(1000));
  CHECK(is(turn(jump, at(1020) + 3 * 1440, false), Do::WAIT, 81));
  CHECK(!jump.holding(0x90000000u));

  // The wait runs on over midnight at a month's end: 11:59 PM on January
  // 31, held up, still plays at 12:02 AM.
  LibItem last[1] = {timed(95, LIB_TIME, 1439)};
  const int32_t jan31 = lib_day_number(2027, 1, 31) * kLibMinutes, feb1 = lib_day_number(2027, 2, 1) * kLibMinutes;
  LibTime month;
  CHECK(is(turn(month, jan31 + 1438, true, last, 1), Do::NONE, 0));
  CHECK(is(turn(month, jan31 + 1439, false, last, 1), Do::WAIT, 95));
  CHECK(is(turn(month, feb1 + 2, true, last, 1), Do::SHOW, 95));

  // The clocks go back an hour at 2 AM: 1:30 AM comes twice, and so does
  // its picture. A clock set back two minutes brings nothing again.
  LibItem early[1] = {timed(96, LIB_TIME, 90)};
  LibTime back;
  CHECK(is(turn(back, at(89), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(back, at(90), true, early, 1), Do::SHOW, 96));
  CHECK(is(turn(back, at(91), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(back, at(89), true, early, 1), Do::NONE, 0));  // set back two minutes
  CHECK(is(turn(back, at(90), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(back, at(119), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(back, at(60), true, early, 1), Do::NONE, 0));  // 2:00 AM is 1:00 AM again
  CHECK(is(turn(back, at(90), true, early, 1), Do::SHOW, 96));
  // Set back by kLibTimeLate, counted from the clock's last reading and
  // not from the minute looked at next: nothing again. A minute more is a
  // new start.
  LibTime fixed;
  CHECK(is(turn(fixed, at(89), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(fixed, at(90), true, early, 1), Do::SHOW, 96));
  CHECK(is(turn(fixed, at(94), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(fixed, at(89), true, early, 1), Do::NONE, 0));  // five minutes back
  CHECK(is(turn(fixed, at(90), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(fixed, at(95), true, early, 1), Do::NONE, 0));
  CHECK(is(turn(fixed, at(89), true, early, 1), Do::NONE, 0));  // six
  CHECK(is(turn(fixed, at(90), true, early, 1), Do::SHOW, 96));
  // They go forward at 2 AM: 2:30 AM never comes, and its picture waits a day.
  LibItem skipped[1] = {timed(97, LIB_TIME, 150)};
  LibTime ahead;
  CHECK(is(turn(ahead, at(119), true, skipped, 1), Do::NONE, 0));
  CHECK(is(turn(ahead, at(180), true, skipped, 1), Do::NONE, 0));
  CHECK(is(turn(ahead, at(150, 1), true, skipped, 1), Do::SHOW, 97));
  // The log's time, as a clock reads it.
  char text[12];
  lib_clock_text(1020, text, sizeof(text));
  CHECK(std::string(text) == "5:00 PM");
  lib_clock_text(0, text, sizeof(text));
  CHECK(std::string(text) == "12:00 AM");
  lib_clock_text(725, text, sizeof(text));
  CHECK(std::string(text) == "12:05 PM");
  lib_clock_text(1439, text, sizeof(text));
  CHECK(std::string(text) == "11:59 PM");
  lib_clock_text(450, text, sizeof(text));
  CHECK(std::string(text) == "7:30 AM");

  // A set's t.
  uint16_t m = 7;
  CHECK(lib_parse_minute("0", m) && m == 0);
  CHECK(lib_parse_minute("1439", m) && m == 1439);
  CHECK(lib_parse_minute("0450", m) && m == 450);
  CHECK(lib_parse_minute("9999", m) && m == 9999);  // lib_change refuses it
  m = 7;
  for (const char *bad : {"", "-1", "+5", "17:00", "5pm", "12345", " 5", "5 ", "1e3"})
    CHECK(!lib_parse_minute(bad, m) && m == 7);
  LibItem it = item(1, LIB_BETWEEN);
  const char *why = nullptr;
  LibChange c;
  c.has_rules = true;
  c.rules = LIB_TIME;
  c.has_tod = true;
  c.tod = 1020;
  CHECK(lib_change(it, c, &why) && it.rules == LIB_TIME && it.tod == 1020);
  c.tod = 1439;
  CHECK(lib_change(it, c, &why) && it.tod == 1439);
  c.tod = 0;
  CHECK(lib_change(it, c, &why) && it.tod == 0);
  // A time a day doesn't have is refused, the rule and the name with it.
  it.tod = 1020;
  c.tod = 1440;
  c.rules = LIB_BETWEEN;
  c.name = "Other";
  CHECK(!lib_change(it, c, &why) && std::strstr(why, "time isn't one") != nullptr);
  CHECK(it.rules == LIB_TIME && it.tod == 1020 && std::strcmp(it.name, "Other") != 0);
  // The rule off keeps the time for when it comes back on, and the list sends it.
  LibChange off;
  off.has_rules = true;
  off.rules = 0;
  CHECK(lib_change(it, off, &why) && it.rules == 0 && it.tod == 1020);
  char buf[256];
  lib_item_json(buf, sizeof(buf), it, "png", true);
  CHECK(std::strstr(buf, "\"t\":1020}") != nullptr);
}

// Pin as the idle screen: a pinned picture keeps the picture card while the
// screen is idle, and several take turns.
static void test_pin() {
  LibItem items[4] = {item(90, LIB_BETWEEN), item(91, LIB_PIN), item(92, LIB_PIN | LIB_BETWEEN), item(93, LIB_WIN)};
  CHECK(lib_next_with(items, 4, 0, LIB_PIN) == 1);
  CHECK(lib_next_with(items, 4, 91, LIB_PIN) == 2);
  CHECK(lib_next_with(items, 4, 92, LIB_PIN) == 1);
  CHECK(lib_next_with(items, 2, 91, LIB_PIN) == 1);  // one alone comes round to itself
  CHECK(lib_next_with(items, 1, 0, LIB_PIN) == -1);
  CHECK(lib_next_turn(items + 1, 1, 0, kNoClock) == -1);  // pinned only: no turn of its own

  LibPinIn in;
  CHECK(lib_pin_step(in) == LibPin::TURNS);  // nothing pinned
  in.pinned = true;
  CHECK(lib_pin_step(in) == LibPin::TURNS);  // Show between games off
  in.on = true;
  CHECK(lib_pin_step(in) == LibPin::HOLD);   // a game on
  in.shown = true;                           // a turn's picture still up as the game starts comes down
  CHECK(lib_pin_step(in) == LibPin::DOWN);
  in.shown = false;
  in.idle = true;
  in.next_id = 91;
  in.asked_ms = 60000;                       // none asked for in the last minute
  CHECK(lib_pin_step(in) == LibPin::SHOW);
  // Asked for and not up: its file didn't load. The next try waits
  // kLibPinRetryMs (10 s, by hand), so a bad file isn't read on every tick.
  in.up = true;
  in.asked_ms = 250;
  CHECK(lib_pin_step(in) == LibPin::WAIT);
  in.asked_ms = 9999;
  CHECK(lib_pin_step(in) == LibPin::WAIT);
  in.asked_ms = 10000;
  CHECK(lib_pin_step(in) == LibPin::SHOW);
  in.idle = false;                           // a card comes up while it waits
  in.asked_ms = 250;
  CHECK(lib_pin_step(in) == LibPin::HOLD);
  in.up = false;                             // and is gone: the wait is still on
  in.idle = true;
  CHECK(lib_pin_step(in) == LibPin::WAIT);
  in.asked_ms = 60000;
  CHECK(lib_pin_step(in) == LibPin::SHOW);
  in.up = true;
  // Up: it stays for its time, and alone it stays for another.
  in.up = in.shown = true;
  in.shown_id = 91;
  in.page_ms = 10000;
  in.up_ms = 9999;
  CHECK(lib_pin_step(in) == LibPin::KEEP);
  in.up_ms = 10000;
  CHECK(lib_pin_step(in) == LibPin::AGAIN);
  // A second one pinned has the next stint.
  in.next_id = 92;
  CHECK(lib_pin_step(in) == LibPin::SHOW);
  in.up_ms = 500;
  CHECK(lib_pin_step(in) == LibPin::KEEP);
  // A game, a page or another card takes the screen: down, then it waits.
  in.idle = false;
  CHECK(lib_pin_step(in) == LibPin::DOWN);
  in.shown = false;
  CHECK(lib_pin_step(in) == LibPin::HOLD);
  // Show now went over it and is done (the card's picture is gone): back up,
  // with no wait, as it was asked for long before.
  in.idle = true;
  CHECK(lib_pin_step(in) == LibPin::SHOW);
  // A turn's picture is up when one is pinned: the pinned one takes its place.
  in.up = false;
  in.shown = true;
  in.shown_id = 90;
  in.up_ms = 500;
  CHECK(lib_pin_step(in) == LibPin::SHOW);
  in.up = true;
  in.shown = false;
  // Unpinned, or Show between games off, while it is up: down, and the turns go on.
  in.shown = true;
  in.pinned = false;
  CHECK(lib_pin_step(in) == LibPin::DOWN);
  in.pinned = true;
  in.on = false;
  CHECK(lib_pin_step(in) == LibPin::DOWN);
  in.shown = false;
  CHECK(lib_pin_step(in) == LibPin::HOLD);  // one tick to forget it was up
  in.up = false;
  CHECK(lib_pin_step(in) == LibPin::TURNS);

  // Two pinned, 91 up with its time over, and 92's file doesn't load: 91
  // stays, has another stint, and then 92 is asked for again.
  LibItem two[2] = {item(91, LIB_PIN), item(92, LIB_PIN)};
  uint32_t last = 91;
  LibPinIn p;
  p.pinned = p.on = p.idle = p.up = p.shown = true;
  p.shown_id = 91;
  p.page_ms = p.up_ms = 10000;
  auto step = [&]() {
    p.next_id = two[lib_next_with(two, 2, last, LIB_PIN)].id;
    const LibPin s = lib_pin_step(p);
    last = lib_pin_last(s, p, last);
    return s;
  };
  CHECK(step() == LibPin::SHOW && p.next_id == 92 && last == 92);
  p.up_ms = 500;  // 92 didn't load, 91 is still up and its time starts again
  CHECK(step() == LibPin::KEEP && last == 92);
  p.up_ms = 10000;
  CHECK(step() == LibPin::AGAIN && last == 91);
  CHECK(step() == LibPin::SHOW && p.next_id == 92 && last == 92);
  p.shown_id = 92;  // it loaded this time, and 91 is next
  CHECK(step() == LibPin::SHOW && p.next_id == 91 && last == 91);
  // A pinned picture that never loads: six asks 10 s apart, then the turns
  // and the cards go on and it is asked for every 5 minutes.
  {
    LibPinIn f;
    f.pinned = f.on = f.idle = true;
    f.next_id = 91;
    f.page_ms = 10000;
    f.asked_ms = 60000;  // the first ask: nothing was asked for lately
    for (int i = 1; i <= 6; i++) {
      LibPin s = lib_pin_step(f);
      CHECK(s == LibPin::SHOW);
      f.tries = lib_pin_tries(s, f);
      CHECK(f.tries == i);
      f.up = true;  // asked for, and nothing came up
      f.asked_ms = 9999;
      s = lib_pin_step(f);
      CHECK(s == (i < 6 ? LibPin::WAIT : LibPin::LATER));
      CHECK(lib_pin_tries(s, f) == i);
      f.asked_ms = 10000;
      if (i == 6)
        CHECK(lib_pin_step(f) == LibPin::LATER);
    }
    f.up = false;  // LATER let go of the card
    f.asked_ms = 5 * 60 * 1000 - 1;
    CHECK(lib_pin_step(f) == LibPin::LATER);
    // A turn's picture up meanwhile stays: the pin doesn't go over it.
    f.shown = true;
    f.shown_id = 7;
    f.up_ms = 3000;
    CHECK(lib_pin_step(f) == LibPin::LATER);
    // A game starts: it comes down like any picture.
    f.idle = false;
    CHECK(lib_pin_step(f) == LibPin::DOWN);
    f.idle = true;
    // The 5 minutes are up: asked for again, over the turn's picture.
    f.asked_ms = 5 * 60 * 1000;
    LibPin s = lib_pin_step(f);
    CHECK(s == LibPin::SHOW);
    f.tries = lib_pin_tries(s, f);
    CHECK(f.tries == 7);
    // It didn't load and the turn's picture is still up: that one has its
    // time, then the turns go on again.
    f.up = true;
    f.asked_ms = f.up_ms = 100;
    CHECK(lib_pin_step(f) == LibPin::KEEP && lib_pin_tries(LibPin::KEEP, f) == 7);
    f.asked_ms = f.up_ms = 10000;
    CHECK(lib_pin_step(f) == LibPin::LATER);
    // This time it loads: it stays, and the tries start from none.
    f.shown_id = 91;
    f.shown_pinned = true;
    f.up_ms = 100;
    s = lib_pin_step(f);
    CHECK(s == LibPin::KEEP && lib_pin_tries(s, f) == 0);
    f.up_ms = 10000;
    s = lib_pin_step(f);
    CHECK(s == LibPin::AGAIN && lib_pin_tries(s, f) == 0);
    // Unpinned, or Show between games off: none to count.
    f.tries = 9;
    f.pinned = false;
    CHECK(lib_pin_tries(lib_pin_step(f), f) == 0);
    f.pinned = true;
    f.on = false;
    CHECK(lib_pin_tries(lib_pin_step(f), f) == 0);
    // The count stops at the top of its byte.
    f.on = true;
    f.up = f.shown = false;
    f.tries = 255;
    f.asked_ms = 5 * 60 * 1000;
    CHECK(lib_pin_step(f) == LibPin::SHOW && lib_pin_tries(LibPin::SHOW, f) == 255);
  }
  // Two pinned and one never loads: the other is up, so the tries stay low
  // and the board is never given back to the turns.
  {
    LibItem both[2] = {item(91, LIB_PIN), item(92, LIB_PIN)};
    uint32_t at = 91;
    LibPinIn q;
    q.pinned = q.on = q.idle = q.up = q.shown = q.shown_pinned = true;
    q.shown_id = 91;
    q.page_ms = 10000;
    uint8_t most = 0;
    for (int i = 0; i < 40; i++) {
      q.up_ms = i % 2 ? 500 : 10000;  // a stint over, then just begun
      q.next_id = both[lib_next_with(both, 2, at, LIB_PIN)].id;
      const LibPin s = lib_pin_step(q);
      CHECK(s != LibPin::LATER && s != LibPin::WAIT);
      q.tries = lib_pin_tries(s, q);
      at = lib_pin_last(s, q, at);
      if (q.tries > most)
        most = q.tries;
    }
    CHECK(most == 1);
  }
  // Eight pinned and only the first loads: seven failed asks in a row, one
  // after each of its stints, and it keeps the board all the while.
  {
    LibItem eight[8];
    for (int i = 0; i < 8; i++)
      eight[i] = item(91 + i, LIB_PIN);
    uint32_t at = 91;
    LibPinIn e;
    e.pinned = e.on = e.idle = e.up = e.shown = e.shown_pinned = true;
    e.shown_id = 91;
    e.page_ms = 10000;
    int asks = 0, stints = 0;
    uint8_t most = 0;
    for (int i = 0; i < 60; i++) {
      e.up_ms = i % 2 ? 500 : 10000;
      e.next_id = eight[lib_next_with(eight, 8, at, LIB_PIN)].id;
      const LibPin s = lib_pin_step(e);
      CHECK(s == (i % 2 ? LibPin::KEEP : e.next_id == 91 ? LibPin::AGAIN : LibPin::SHOW));
      asks += s == LibPin::SHOW;
      stints += s == LibPin::AGAIN;
      e.tries = lib_pin_tries(s, e);
      at = lib_pin_last(s, e, at);
      if (e.tries > most)
        most = e.tries;
    }
    // 30 stints end: 7 asks then its own turn, three times over, then 6 asks.
    CHECK(asks == 27 && stints == 3 && most == 1);
  }
  // One pinned alone: every stint is its own.
  last = 91;
  p.shown_id = 91;
  CHECK(lib_pin_last(LibPin::AGAIN, p, last) == 91 && lib_pin_last(LibPin::KEEP, p, 7) == 7 &&
        lib_pin_last(LibPin::DOWN, p, 7) == 7);
}

// Which picture has the turn when two rules match: a picture dated today
// takes every turn that day, ahead of the ones that take turns between
// games, and dated pictures share the day among themselves.
static void test_rule_order() {
  // 20 and 23 take turns between games, 21 is dated Dec 25, 22 is dated
  // Dec 25 and takes turns between games too, 24 is dated Jul 4 only.
  LibItem items[5] = {item(20, LIB_BETWEEN), dated(21, LIB_DATE, 12, 25), dated(22, LIB_DATE | LIB_BETWEEN, 12, 25),
                      item(23, LIB_BETWEEN), dated(24, LIB_DATE, 7, 4)};
  const LibNow xmas = on(12, 25), other = on(3, 9);
  // Dec 25: the two dated pictures take every turn, round and round.
  CHECK(lib_next_turn(items, 5, 0, xmas) == 1);
  CHECK(lib_next_turn(items, 5, 21, xmas) == 2);
  CHECK(lib_next_turn(items, 5, 22, xmas) == 1);
  CHECK(lib_next_turn(items, 5, 20, xmas) == 1);  // after one that took turns before the day began
  CHECK(lib_next_turn(items, 5, 24, xmas) == 1);  // from the end, round to the top
  // Another day: only the pictures that take turns between games, 22 among them.
  CHECK(lib_next_turn(items, 5, 0, other) == 0);
  CHECK(lib_next_turn(items, 5, 20, other) == 2);
  CHECK(lib_next_turn(items, 5, 22, other) == 3);
  CHECK(lib_next_turn(items, 5, 23, other) == 0);
  // Jul 4: the one dated picture has every turn.
  CHECK(lib_next_turn(items, 5, 24, on(7, 4)) == 4);
  // No clock yet: a date can't match, so a dated picture waits.
  CHECK(lib_next_turn(items, 5, 20, kNoClock) == 2);
  CHECK(lib_next_turn(items + 1, 1, 0, kNoClock) == -1);
  // A date with On a date off plays no part.
  LibItem off = dated(30, LIB_BETWEEN, 3, 9);
  LibItem pair[2] = {item(31, LIB_BETWEEN), off};
  CHECK(lib_next_turn(pair, 2, 0, other) == 0);
  CHECK(lib_next_turn(pair, 2, 31, other) == 1);
  // A dated picture alone and no picture between games: it plays only on its day.
  LibItem only[1] = {dated(40, LIB_DATE, 2, 29)};
  CHECK(lib_next_turn(only, 1, 40, on(2, 29)) == 0);
  CHECK(lib_next_turn(only, 1, 40, on(3, 1)) == -1);
}

// Game day morning: which games make now a morning, and where the morning
// pictures take their turns.
static void test_morning() {
  // 9:30 AM on Dec 22, as epoch seconds; the game's own local date is
  // given apart, as the firmware works it out.
  const int64_t now = 1766395800;
  LibNow at = on(12, 22);
  LibGame g;
  g.pre = true;
  g.kickoff = now + 9 * 3600;  // 6:30 PM
  g.month = 12;
  g.day = 22;
  CHECK(lib_game_morning(at, 9, now, g));
  CHECK(lib_game_morning(at, 6, now, g));    // from 6 AM
  CHECK(!lib_game_morning(at, 5, now, g));   // not before
  CHECK(lib_game_morning(at, 11, now, g));   // to 11:59
  CHECK(!lib_game_morning(at, 12, now, g));  // noon ends it
  CHECK(!lib_game_morning(kNoClock, 9, now, g));  // no clock yet
  LibGame t = g;
  t.day = 23;  // tomorrow's game
  CHECK(!lib_game_morning(at, 9, now, t));
  t = g;
  t.month = 1;  // the 22nd of another month
  CHECK(!lib_game_morning(at, 9, now, t));
  t = g;
  t.pre = false;  // running or over
  CHECK(!lib_game_morning(at, 9, now, t));
  t = g;
  t.kickoff = now + 1800;  // a 10 AM tip still to come
  CHECK(lib_game_morning(at, 9, now, t));
  t.kickoff = now;  // its kickoff, not started: a delay, the morning is over
  CHECK(!lib_game_morning(at, 9, now, t));
  t.kickoff = now - 600;
  CHECK(!lib_game_morning(at, 9, now, t));

  // Where they take turns: 50 between games, 51 game day morning, 52
  // both, 53 dated Dec 22, 54 morning and dated another day.
  LibItem items[5] = {item(50, LIB_BETWEEN), item(51, LIB_MORNING), item(52, LIB_MORNING | LIB_BETWEEN),
                      dated(53, LIB_DATE, 12, 22), dated(54, LIB_MORNING | LIB_DATE, 7, 4)};
  LibNow plain = on(3, 9), morning = on(3, 9);
  morning.morning = true;
  // No morning: the morning-only ones wait.
  CHECK(lib_next_turn(items, 5, 50, plain) == 2);
  CHECK(lib_next_turn(items, 5, 52, plain) == 0);
  // A morning: they join the turns of the ones between games, in order.
  CHECK(lib_next_turn(items, 5, 50, morning) == 1);
  CHECK(lib_next_turn(items, 5, 51, morning) == 2);
  CHECK(lib_next_turn(items, 5, 52, morning) == 4);
  CHECK(lib_next_turn(items, 5, 54, morning) == 0);
  // The morning of a picture's date: the dated one still has every turn.
  LibNow both = on(12, 22);
  both.morning = true;
  CHECK(lib_next_turn(items, 5, 50, both) == 3);
  CHECK(lib_next_turn(items, 5, 53, both) == 3);
  // Morning pictures alone: none takes turns until a morning.
  LibItem only[1] = {item(60, LIB_MORNING)};
  CHECK(lib_next_turn(only, 1, 0, plain) == -1);
  CHECK(lib_next_turn(only, 1, 0, morning) == 0);
}

// A change from POST ?set=: what it takes and what it refuses, with the
// picture left as it was.
static void test_change() {
  LibItem it = item(1, LIB_BETWEEN);
  lib_set_name(it, "Cake");
  const char *why = nullptr;
  LibChange c;
  c.has_rules = true;
  c.rules = LIB_BETWEEN | LIB_DATE;  // On a date with no date yet
  CHECK(!lib_change(it, c, &why) && std::strcmp(why, "Pick a date for On a date.") == 0);
  CHECK(it.rules == LIB_BETWEEN && it.day == 0);
  c.has_date = true;
  c.month = 2;
  c.day = 29;  // a leap day is a date
  CHECK(lib_change(it, c, &why));
  CHECK(it.rules == (LIB_BETWEEN | LIB_DATE) && it.month == 2 && it.day == 29);
  CHECK(std::strcmp(it.name, "Cake") == 0);  // no name in the change: kept
  // Dates that aren't: Feb 30, Apr 31, month 0 and 13, day 0.
  const uint8_t bad[][2] = {{2, 30}, {4, 31}, {0, 1}, {13, 1}, {6, 0}};
  for (const auto &b : bad) {
    LibChange d;
    d.has_date = true;
    d.month = b[0];
    d.day = b[1];
    d.has_rules = true;
    d.rules = LIB_BETWEEN;  // with a rule change, both are refused together
    CHECK(!lib_change(it, d, &why) && std::strcmp(why, "That date isn't one. Pick a month and a day in it.") == 0);
    CHECK(it.rules == (LIB_BETWEEN | LIB_DATE) && it.month == 2 && it.day == 29);
  }
  // Dec 31 and Jan 1, the ends of the year.
  LibChange e;
  e.has_date = true;
  e.month = 12;
  e.day = 31;
  CHECK(lib_change(it, e, &why) && it.month == 12 && it.day == 31);
  e.month = 1;
  e.day = 1;
  CHECK(lib_change(it, e, &why) && it.month == 1 && it.day == 1);
  // A rule this build doesn't play is refused, the rest of the change too.
  const uint8_t unplayed[] = {64, 128, 255};
  for (uint8_t r : unplayed) {
    LibChange u;
    u.has_rules = true;
    u.rules = (uint8_t) (LIB_BETWEEN | r);
    u.name = "Other";
    CHECK(!lib_change(it, u, &why) && std::strstr(why, "doesn't play that rule") != nullptr);
    CHECK(it.rules == (LIB_BETWEEN | LIB_DATE) && std::strcmp(it.name, "Cake") == 0);
  }
  // Every rule off: kept, the picture waits until one is on.
  LibChange none;
  none.has_rules = true;
  none.rules = 0;
  CHECK(lib_change(it, none, &why) && it.rules == 0);
  // Off, the date stays for when On a date comes back on.
  CHECK(it.month == 1 && it.day == 1);
  LibChange back;
  back.has_rules = true;
  back.rules = LIB_DATE;
  CHECK(lib_change(it, back, &why) && it.rules == LIB_DATE);
  // A name alone.
  LibChange n;
  n.name = "Party";
  CHECK(lib_change(it, n, &why) && std::strcmp(it.name, "Party") == 0 && it.rules == LIB_DATE);
}

// A set's r, m or d as the request carries it: digits only, 0 to 255.
static void test_parse_rules() {
  uint8_t r = 99;
  CHECK(lib_parse_byte("0", r) && r == 0);
  CHECK(lib_parse_byte("1", r) && r == 1);
  CHECK(lib_parse_byte("017", r) && r == 17);
  CHECK(lib_parse_byte("255", r) && r == 255);
  r = 99;
  const char *const bad[] = {"", "256", "1000", "-1", "+1", "1x", "x", " 1", "1 ", "0x1", "99999999999"};
  for (const char *b : bad)
    CHECK(!lib_parse_byte(b, r));
  CHECK(r == 99);  // a refused value leaves it as it was
}

// The store saves a change, and a restart reads it back.
static void test_change_saved() {
  wipe_dir();
  uint32_t ia = 0;
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    std::vector<uint8_t> a = load("box_d2.gif");
    upload(s, a, "A", ia);
    LibChange c;
    c.has_rules = true;
    c.rules = LIB_DATE;
    c.has_date = true;
    c.month = 10;
    c.day = 31;
    const char *why = nullptr;
    CHECK(s.change(ia, c, &why) == MediaStore::Change::SAVED);
    CHECK(s.change(ia + 1, c, &why) == MediaStore::Change::NO_PICTURE);
    c.rules = 64;  // no rule has this bit
    CHECK(s.change(ia, c, &why) == MediaStore::Change::REFUSED);
    // Oct 31 only: no turn before the clock is set or on another day.
    LibItem next;
    CHECK(s.try_next_turn(0, kNoClock, next) == 0);
    CHECK(s.try_next_turn(0, on(10, 30), next) == 0);
    CHECK(s.try_next_turn(0, on(10, 31), next) == 1 && next.id == ia);
  }
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  LibItem it;
  CHECK(s.find(ia, it) && it.rules == LIB_DATE && it.month == 10 && it.day == 31);
}

static void test_page_time() {
  CHECK(lib_page_ms(0) == 10000);       // a still picture: 10 s
  CHECK(lib_page_ms(3000) == 12000);    // four passes of a 3 s loop reach 10 s
  CHECK(lib_page_ms(10000) == 10000);
  CHECK(lib_page_ms(45000) == 45000);   // one pass of a long GIF
  CHECK(lib_page_ms(150000) == 60000);  // a minute at most
}

static void test_play_reads() {
  wipe_dir();
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("noise.gif");
  uint32_t ia = 0, ib = 0;
  upload(s, a, "A", ia);
  upload(s, b, "B", ib);
  LibItem next;
  CHECK(s.try_next_turn(0, kNoClock, next) == 1 && next.id == ia);
  CHECK(s.try_next_turn(ia, kNoClock, next) == 1 && next.id == ib);
  CHECK(s.try_next_turn(ib, kNoClock, next) == 1 && next.id == ia);
  // The file comes back whole for the picture card.
  PsBytes file;
  CHECK(s.try_find(ib, next) == 1 && s.read(next, file));
  CHECK(std::vector<uint8_t>(file.data(), file.data() + file.size()) == b);
  // Deleted after the lookup gave it: no file, and out is left empty,
  // whatever it held before.
  CHECK(s.try_find(ia, next) == 1);
  s.remove(ia);
  CHECK(!s.read(next, file));
  CHECK(file.empty() && file.data() == nullptr);
  CHECK(s.try_find(ib, next) == 1 && s.read(next, file) && file.size() == b.size());
  CHECK(!s.read(LibItem{}, file));  // no picture at all
  CHECK(file.empty());
  s.remove(ib);
  CHECK(s.try_next_turn(0, kNoClock, next) == 0);
}

// Open files of this process, to see a load keeps none open between pieces.
static int open_fds() {
  int n = 0;
  if (DIR *d = opendir("/proc/self/fd")) {
    while (readdir(d) != nullptr)
      n++;
    closedir(d);
  }
  return n;
}

// A file read in pieces across loop passes comes back the same as in one
// read, with no file left open between pieces, and a picture deleted part
// way stops the load with its block freed.
static void test_load_pieces() {
  wipe_dir();
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  std::vector<uint8_t> b = load("noise.gif"), a = load("box_d2.gif");
  uint32_t ib = 0, ia = 0;
  upload(s, b, "B", ib);
  upload(s, a, "A", ia);
  LibItem it;
  CHECK(s.try_find(ib, it) == 1 && it.bytes == 7009);  // the fixture's size on disk
  MediaStore::Load ld;
  CHECK(!ld.active());
  const int fds = open_fds();
  CHECK(s.load_start(it, ld) && ld.active() && ld.done == 0 && ld.file.size() == 7009);
  CHECK(ld.held.load() == 7009);  // the web server task counts this block as free for Show now
  // 7009 bytes in pieces of 1000: seven whole pieces, then the last 9.
  int pieces = 0, got = 0;
  while ((got = s.load_piece(ld, 1000)) == 0) {
    pieces++;
    CHECK(ld.done == (size_t) pieces * 1000);
    CHECK(open_fds() == fds);
  }
  CHECK(got == 1 && pieces == 7 && ld.done == 7009);
  CHECK(open_fds() == fds);
  CHECK(std::vector<uint8_t>(ld.file.data(), ld.file.data() + ld.file.size()) == b);
  CHECK(s.load_piece(ld, 1000) == 1);  // in: asking again reads nothing more
  CHECK(ld.done == 7009);
  // One piece bigger than the file reads it in one.
  CHECK(s.load_start(it, ld) && s.load_piece(ld, 32 * 1024) == 1);
  CHECK(std::vector<uint8_t>(ld.file.data(), ld.file.data() + ld.file.size()) == b);
  // A second start drops what the first held.
  LibItem ia_it;
  CHECK(s.try_find(ia, ia_it) == 1 && s.load_start(ia_it, ld) && ld.it.id == ia && ld.done == 0);
  CHECK(s.load_piece(ld, 100) == 0 && s.load_piece(ld, 1000) == 1);
  CHECK(std::vector<uint8_t>(ld.file.data(), ld.file.data() + ld.file.size()) == a);
  // Deleted part way: the next piece fails, and the load is emptied.
  CHECK(s.load_start(it, ld) && s.load_piece(ld, 1000) == 0);
  CHECK(s.remove(ib));
  CHECK(s.load_piece(ld, 1000) == -1);
  CHECK(!ld.active() && ld.file.empty() && ld.done == 0 && ld.held.load() == 0);
  CHECK(s.load_piece(ld, 1000) == -1);  // nothing going
  CHECK(open_fds() == fds);
  // No picture, an empty item, or a store that never set up: nothing starts.
  CHECK(!s.load_start(LibItem{}, ld) && !ld.active());
  LibItem empty = ia_it;
  empty.bytes = 0;
  CHECK(!s.load_start(empty, ld) && !ld.active());
  MediaStore none;
  CHECK(!none.load_start(ia_it, ld) && !ld.active());
  // clear() frees the block.
  CHECK(s.load_start(ia_it, ld) && ld.active());
  ld.clear();
  CHECK(!ld.active() && ld.file.data() == nullptr && ld.done == 0 && ld.held.load() == 0);
  s.remove(ia);
}

// A delete of several: one save of the list, the files gone after it, and
// none gone when the save fails.
static void test_remove_many() {
  wipe_dir();
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("box_d3.gif"), c = load("still.gif");
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  uint32_t id[5] = {};
  const std::vector<uint8_t> *files[5] = {&a, &b, &c, &a, &b};
  const char *names[5] = {"A", "B", "C", "D", "E"};
  for (int i = 0; i < 5; i++)
    upload(s, *files[i], names[i], id[i]);
  CHECK(s.count() == 5);
  // B and D, D named twice, and an id the library never had.
  const uint32_t del[4] = {id[1], id[3], id[3], 4242};
  const uint32_t v = s.version();
  bool saved = false;
  CHECK(s.remove_many(del, 4, &saved) == 2);
  CHECK(saved);
  CHECK(s.version() == v + 1);  // one save of the list
  std::vector<LibItem> l = listed(s);
  CHECK(l.size() == 3);
  if (l.size() == 3)
    CHECK(l[0].id == id[0] && l[1].id == id[2] && l[2].id == id[4]);
  char file[32];
  snprintf(file, sizeof(file), "%08x.gif", (unsigned) id[1]);
  CHECK(!exists(file));
  snprintf(file, sizeof(file), "%08x.gif", (unsigned) id[0]);
  CHECK(exists(file));
  CHECK(files_in_dir() == 4);  // three pictures and the index
  // The saved list matches: a restart lists the same three in order.
  {
    MediaStore again;
    CHECK(again.setup(g_dir.c_str(), area_space, png_check));
    std::vector<LibItem> r = listed(again);
    CHECK(r.size() == 3);
    if (r.size() == 3)
      CHECK(r[0].id == id[0] && std::strcmp(r[0].name, "A") == 0 && r[1].id == id[2] && r[2].id == id[4] &&
            std::strcmp(r[2].name, "E") == 0);
  }
  // Nothing listed among the ids: nothing saved, nothing gone.
  const uint32_t none[2] = {id[1], 4242};
  CHECK(s.remove_many(none, 2, &saved) == 0 && saved && s.count() == 3);
  // A save that fails takes none of them.
  CHECK(mkdir((g_dir + "/index.tmp").c_str(), 0755) == 0);
  const uint32_t two[2] = {id[0], id[4]};
  CHECK(s.remove_many(two, 2, &saved) == 0);
  CHECK(!saved && s.count() == 3);
  snprintf(file, sizeof(file), "%08x.gif", (unsigned) id[4]);
  CHECK(exists(file));
  rmdir((g_dir + "/index.tmp").c_str());
  // With the save working again, both go.
  CHECK(s.remove_many(two, 2, &saved) == 2 && saved && s.count() == 1);
  // More ids than a batch: the first kLibRemoveBatch go, the rest stay.
  std::vector<uint32_t> many(::espn::kLibRemoveBatch + 2);
  for (uint32_t &i : many)
    upload(s, c, "Many", i);
  CHECK(s.count() == 1 + (int) many.size());
  CHECK(s.remove_many(many.data(), (int) many.size(), &saved) == ::espn::kLibRemoveBatch && saved);
  CHECK(s.count() == 3);
  LibItem it;
  CHECK(s.find(many.back(), it) && !s.find(many.front(), it));
}

// The main loop's lookups never wait: while another task holds the store's
// lock (a save of the list), they answer -1 and the caller asks again later.
struct HeldStore : MediaStore {
  std::mutex &lock() { return this->lock_; }
};

// LittleFS on the panel refuses to unlink a file that is open (EBUSY);
// POSIX removes it. These paths answer EBUSY, as files the main loop is
// reading would.
static std::vector<std::string> g_busy;
static int g_fail_errno = EBUSY;  // what a path in g_busy answers
// Called once, inside the next refused unlink, then cleared.
static void (*g_on_refuse)() = nullptr;
static int busy_unlink(const char *path) {
  for (const std::string &b : g_busy)
    if (b == path) {
      if (void (*f)() = g_on_refuse) {
        g_on_refuse = nullptr;
        f();
      }
      errno = g_fail_errno;
      return -1;
    }
  return unlink(path);
}

static std::string pic_path(uint32_t id, const char *kind = "gif") {
  char name[32];
  snprintf(name, sizeof(name), "/%08x.%s", (unsigned) id, kind);
  return g_dir + name;
}

static bool on_disk(const std::string &path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

// A delete while the main loop reads the picture's file: the picture leaves
// the list at once, and its file goes when the read ends or at the next
// library request, not at the next start.
static void test_delete_while_read() {
  wipe_dir();
  esphome::gameday::media_unlink_hook = busy_unlink;
  std::vector<uint8_t> a = load("noise.gif"), b = load("box_d3.gif"), c = load("still.gif");
  HeldStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  uint32_t ia = 0, ib = 0, ic = 0;
  upload(s, a, "A", ia);
  upload(s, b, "B", ib);
  upload(s, c, "C", ic);

  // The kept space figure, and A's room in it worked out by hand: 7009
  // bytes take two 4 KB blocks (the first holds 4096 bytes, the second
  // 4092 after its pointer back), plus a picture's 256-byte share of the
  // folder's metadata.
  size_t total = 0, used0 = 0, used = 0;
  CHECK(a.size() == 7009);
  CHECK(s.space(total, used0));
  const size_t a_room = 2 * 4096 + 256;

  // A is open: the delete still answers that it went, and A's room stays
  // counted while its file is there.
  g_busy = {pic_path(ia)};
  CHECK(s.remove(ia));
  CHECK(s.count() == 2 && s.removes_left() == 1);
  CHECK(on_disk(pic_path(ia)));
  CHECK(s.space(total, used) && used == used0);
  // A library request while A is still open keeps it for later.
  s.retry_removes();
  CHECK(on_disk(pic_path(ia)) && s.removes_left() == 1);
  CHECK(s.space(total, used) && used == used0);
  // The read ends (A closed): the next read finishes the delete, and A's
  // room comes off the figure.
  g_busy.clear();
  ::espn::PsBytes file;
  LibItem bi;
  CHECK(s.try_find(ib, bi) == 1 && s.read(bi, file) && file.size() == b.size());
  CHECK(!on_disk(pic_path(ia)) && s.removes_left() == 0);
  CHECK(s.space(total, used) && used == used0 - a_room);
  CHECK(on_disk(pic_path(ib)) && on_disk(pic_path(ic)));

  // The main loop never waits for it: with the store's lock held (a save
  // of the list on the web server task) it leaves the file for later.
  g_busy = {pic_path(ib)};
  CHECK(s.remove(ib));
  g_busy.clear();
  {
    std::lock_guard<std::mutex> held(s.lock());
    s.retry_removes(false);
    CHECK(on_disk(pic_path(ib)) && s.removes_left() == 1);
  }
  // The next library request removes it.
  s.retry_removes();
  CHECK(!on_disk(pic_path(ib)) && s.removes_left() == 0);

  // A delete during one piece of a load read in pieces: the end of the
  // next piece's read finishes it, and the piece after that stops the load
  // with its block freed. A (7009 bytes) comes back for it.
  CHECK(upload(s, a, "A", ia).empty());
  {
    LibItem ai;
    CHECK(s.try_find(ia, ai) == 1);
    MediaStore::Load ld;
    CHECK(s.load_start(ai, ld) && s.load_piece(ld, 1000) == 0);
    g_busy = {pic_path(ia)};
    CHECK(s.remove(ia));
    CHECK(s.removes_left() == 1 && on_disk(pic_path(ia)));
    g_busy.clear();  // the piece reading it has closed it
    CHECK(s.load_piece(ld, 1000) == 0 && ld.done == 2000);
    CHECK(!on_disk(pic_path(ia)) && s.removes_left() == 0);
    CHECK(s.load_piece(ld, 1000) == -1 && !ld.active() && ld.file.empty());
  }

  // A kept file that is gone some other way just leaves the list; the
  // figure isn't moved for it.
  g_busy = {pic_path(ic)};
  CHECK(s.remove(ic));
  CHECK(s.removes_left() == 1);
  g_busy.clear();
  CHECK(unlink(pic_path(ic).c_str()) == 0);
  size_t before = 0;
  CHECK(s.space(total, before));
  s.retry_removes();
  CHECK(s.removes_left() == 0 && s.count() == 0);
  CHECK(s.space(total, used) && used == before);

  // More open files than the store keeps: the extra one waits for the next
  // start, which removes it as a file no list names.
  uint32_t ids[6] = {};
  for (uint32_t &i : ids)
    upload(s, a, "Many", i);
  g_busy.clear();
  for (uint32_t i : ids)
    g_busy.push_back(pic_path(i));
  CHECK(s.remove_many(ids, 5) == 5);
  CHECK(s.count() == 1 && s.removes_left() == 4);
  for (int i = 0; i < 5; i++)
    CHECK(on_disk(pic_path(ids[i])));
  g_busy.clear();
  s.retry_removes();
  CHECK(s.removes_left() == 0);
  for (int i = 0; i < 4; i++)
    CHECK(!on_disk(pic_path(ids[i])));
  CHECK(on_disk(pic_path(ids[4])));
  {
    MediaStore again;
    again.setup(g_dir.c_str(), area_space, png_check);
    CHECK(again.count() == 1 && !on_disk(pic_path(ids[4])) && on_disk(pic_path(ids[5])));
  }
  esphome::gameday::media_unlink_hook = nullptr;
}

// The main loop's read closes, and its retry runs, after a delete's unlink
// was refused but before the store kept the file: the delete's own retry
// removes it, with no other request or read after it.
static HeldStore *g_racing = nullptr;
static void read_ends_now() {
  g_busy.clear();
  g_racing->retry_removes(false);  // finds nothing kept yet
}

static void test_delete_race_and_other_errors() {
  wipe_dir();
  esphome::gameday::media_unlink_hook = busy_unlink;
  std::vector<uint8_t> a = load("box_d2.gif");
  HeldStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  uint32_t ia = 0, ib = 0, ic = 0;
  upload(s, a, "A", ia);
  upload(s, a, "B", ib);
  upload(s, a, "C", ic);

  g_racing = &s;
  g_busy = {pic_path(ia)};
  g_on_refuse = read_ends_now;
  CHECK(s.remove(ia));
  CHECK(!on_disk(pic_path(ia)) && s.removes_left() == 0);
  CHECK(g_on_refuse == nullptr);

  // A failure that isn't a read in the way (EIO) isn't kept: the file
  // waits for the next start, as before.
  g_busy = {pic_path(ib)};
  g_fail_errno = EIO;
  CHECK(s.remove(ib));
  CHECK(on_disk(pic_path(ib)) && s.removes_left() == 0 && s.count() == 1);

  // A kept file whose retry fails with another error leaves the list of
  // kept files, so it never holds a slot until the next start.
  g_busy = {pic_path(ic)};
  g_fail_errno = EBUSY;
  CHECK(s.remove(ic));
  CHECK(s.removes_left() == 1);
  g_fail_errno = EIO;
  s.retry_removes();
  CHECK(s.removes_left() == 0 && on_disk(pic_path(ic)));
  g_busy.clear();
  g_fail_errno = EBUSY;
  esphome::gameday::media_unlink_hook = nullptr;
  {
    MediaStore again;
    again.setup(g_dir.c_str(), area_space, png_check);
    CHECK(again.count() == 0 && !on_disk(pic_path(ib)) && !on_disk(pic_path(ic)));
  }
}

// An upload whose body broke off never reaches commit(): its file stays
// open until a library GET drops it.
static void test_broken_upload() {
  wipe_dir();
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  std::vector<uint8_t> a = load("noise.gif");
  s.begin(a.size());
  s.append(a.data(), a.size() / 2);
  CHECK(exists("upload.tmp"));
  s.drop_broken_upload();
  CHECK(!exists("upload.tmp") && s.count() == 0);
  // Nothing open: nothing changes, and the next upload is kept.
  s.drop_broken_upload();
  uint32_t id = 0;
  CHECK(upload(s, a, "Whole", id) == "");
  CHECK(id != 0 && s.count() == 1 && on_disk(pic_path(id)));
  s.drop_broken_upload();
  CHECK(s.count() == 1 && on_disk(pic_path(id)) && !exists("upload.tmp"));
  // A commit after a dropped upload says it broke off and keeps nothing.
  s.begin(a.size());
  s.append(a.data(), 1000);
  s.drop_broken_upload();
  char err[128];
  uint32_t none = 0;
  CHECK(!s.commit("Late", none, err, sizeof(err)) && none == 0);
  CHECK(std::strcmp(err, "The upload broke off. Try again.") == 0);
  CHECK(s.count() == 1 && !exists("upload.tmp"));
}

static void test_try_lookups() {
  wipe_dir();
  HeldStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("noise.gif");
  uint32_t ia = 0, ib = 0;
  upload(s, a, "A", ia);
  upload(s, b, "B", ib);
  LibItem it;
  CHECK(s.try_find(ib, it) == 1 && it.id == ib && std::strcmp(it.name, "B") == 0);
  CHECK(s.try_find(4242, it) == 0);
  CHECK(s.try_next_turn(ia, kNoClock, it) == 1 && it.id == ib);
  // After your team wins: none has it on, then B does, saved through a set.
  CHECK(s.try_next_with(0, LIB_WIN, it) == 0);
  LibChange win;
  win.has_rules = true;
  win.rules = LIB_WIN;
  const char *why = nullptr;
  CHECK(s.change(ib, win, &why) == MediaStore::Change::SAVED);
  CHECK(s.try_next_with(0, LIB_WIN, it) == 1 && it.id == ib && it.rules == LIB_WIN);
  CHECK(s.try_next_with(ib, LIB_WIN, it) == 1 && it.id == ib);  // one alone has every win
  // It hands the list's version back too, which the change above moved on.
  {
    uint32_t before = 0, after = 0;
    CHECK(s.try_next_with(0, LIB_WIN, it, &before) == 1 && before == s.version());
    auto pinned = win;
    pinned.rules = LIB_WIN | LIB_PIN;
    CHECK(s.change(ib, pinned, &why) == MediaStore::Change::SAVED);
    CHECK(s.try_next_with(0, LIB_WIN, it, &after) == 1 && after != before && after == s.version());
    CHECK(s.change(ib, win, &why) == MediaStore::Change::SAVED);
  }
  CHECK(s.try_next_turn(ib, kNoClock, it) == 1 && it.id == ia);  // and B has no turn between games now
  // A time of day: A at 5 PM, saved and found on that minute only.
  LibTime clock;
  LibTime::Turn turn;
  const int32_t five = 20811 * kLibMinutes + 1020;
  CHECK(s.try_time_turn(clock, five - 1, true, turn, it) && turn.what == LibTime::Do::NONE);
  LibChange at5;
  at5.has_rules = true;
  at5.rules = LIB_BETWEEN | LIB_TIME;
  at5.has_tod = true;
  at5.tod = 1020;
  CHECK(s.change(ia, at5, &why) == MediaStore::Change::SAVED);
  CHECK(s.try_time_turn(clock, five, false, turn, it) && turn.what == LibTime::Do::WAIT && it.id == ia);
  CHECK(s.try_time_turn(clock, five, true, turn, it) && turn.what == LibTime::Do::SHOW && it.id == ia &&
        it.tod == 1020 && turn.minute == 1020);
  CHECK(s.try_time_turn(clock, five, true, turn, it) && turn.what == LibTime::Do::NONE);
  CHECK(s.try_time_turn(clock, five + 1, true, turn, it) && turn.what == LibTime::Do::NONE);
  at5.tod = 1440;
  CHECK(s.change(ia, at5, &why) == MediaStore::Change::REFUSED);
  {
    std::lock_guard<std::mutex> held(s.lock());
    LibItem untouched;
    untouched.id = 7;
    CHECK(s.try_find(ia, untouched) == -1 && untouched.id == 7);
    CHECK(s.try_next_turn(0, kNoClock, untouched) == -1 && untouched.id == 7);
    CHECK(s.try_next_with(0, LIB_WIN, untouched) == -1 && untouched.id == 7);
    uint32_t ver = 77;
    CHECK(s.try_next_with(0, LIB_WIN, untouched, &ver) == -1 && ver == 77);
    LibTime kept = clock;
    CHECK(!s.try_time_turn(clock, five + 1440, true, turn, untouched) && untouched.id == 7 && clock.cur == kept.cur &&
          clock.last == kept.last && clock.after == kept.after);
    CHECK(s.count() == 2);  // count() takes no lock
  }
  s.remove(ia);
  s.remove(ib);
  CHECK(s.try_next_turn(0, kNoClock, it) == 0);
  CHECK(s.count() == 0);
}

static void test_save_fails() {
  wipe_dir();
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("box_d3.gif"), c = load("blue.png");
  uint32_t ia = 0, ib = 0, ic = 0;
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  upload(s, a, "A", ia);
  upload(s, b, "B", ib);
  upload(s, c, "C", ic);
  // A folder where the index's temporary file goes makes every save fail.
  CHECK(mkdir((g_dir + "/index.tmp").c_str(), 0755) == 0);
  CHECK(!s.rename(ib, "New"));
  LibItem it;
  CHECK(s.find(ib, it) && std::strcmp(it.name, "B") == 0);
  // A rule change that isn't saved: the picture keeps its rules and date.
  LibChange rc;
  rc.has_rules = true;
  rc.rules = LIB_DATE;
  rc.has_date = true;
  rc.month = 5;
  rc.day = 5;
  const char *why = nullptr;
  CHECK(s.change(ib, rc, &why) == MediaStore::Change::NOT_SAVED);
  CHECK(s.find(ib, it) && it.rules == LIB_BETWEEN && it.month == 0 && it.day == 0);
  CHECK(!s.remove(ib));
  CHECK(s.count() == 3);
  std::vector<LibItem> l = listed(s);
  CHECK(l.size() == 3 && l[1].id == ib);
  char file[32];
  snprintf(file, sizeof(file), "%08x.gif", (unsigned) ib);
  CHECK(exists(file));
  // An upload that can't be listed leaves no file behind.
  uint32_t id = 0;
  CHECK(upload(s, a, "D", id) == "The panel couldn't save that picture.");
  CHECK(id == 0 && s.count() == 3);
  rmdir((g_dir + "/index.tmp").c_str());
  // After a restart the list is the one last saved, every file still there.
  MediaStore again;
  again.setup(g_dir.c_str(), area_space, png_check);
  l = listed(again);
  CHECK(l.size() == 3);
  if (l.size() == 3)
    CHECK(l[0].id == ia && l[1].id == ib && std::strcmp(l[1].name, "B") == 0 && l[2].id == ic);
  CHECK(files_in_dir() == 4);  // three pictures and the index
}

static void test_strays() {
  // A power cut between a picture's move and the index's save leaves a file
  // no list names: the next start removes it and keeps the rest.
  wipe_dir();
  std::vector<uint8_t> a = load("box_d2.gif");
  uint32_t ia = 0;
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    upload(s, a, "A", ia);
  }
  char stray[32];
  snprintf(stray, sizeof(stray), "%08x.png", (unsigned) (ia + 1));
  for (const char *name : {(const char *) stray, "notes.txt", "0000001.gif", "0000000g.gif"}) {
    FILE *f = fopen((g_dir + "/" + name).c_str(), "wb");
    fputs("left over", f);
    fclose(f);
  }
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  CHECK(s.count() == 1);
  CHECK(!exists(stray));
  // Files that aren't the store's own picture names stay.
  CHECK(exists("notes.txt") && exists("0000001.gif") && exists("0000000g.gif"));
  // The next picture never takes the stray's id.
  uint32_t id = 0;
  CHECK(upload(s, a, "B", id) == "");
  CHECK(id > ia + 1);
}

// How a GET ?file= ends (file_send_end), through the store's real send().
// A client that goes away on the first piece sends 0 bytes, the same count
// as a file that can't be opened, and must not be blamed on the file.
static void test_file_send_end() {
  wipe_dir();
  MediaStore s;
  CHECK(s.setup(g_dir.c_str(), area_space, png_check));
  std::vector<uint8_t> noise = load("noise.gif");  // more than one 4 KB piece
  CHECK(noise.size() > 4096 + 100);
  uint32_t id = 0;
  CHECK(upload(s, noise, "Noise", id, 4096) == "");

  ClientSink all;
  CHECK(file_send_end(s.send(id, client_sink, &all), all.send_failed, all.sent) == FileSendEnd::SENT);
  CHECK(all.sent == noise.size());

  // The client went away on the first piece: nothing counted as sent.
  ClientSink first;
  first.fail_at = 0;
  const bool ok_first = s.send(id, client_sink, &first);
  CHECK(!ok_first && first.sent == 0);
  CHECK(file_send_end(ok_first, first.send_failed, first.sent) == FileSendEnd::CLIENT_GONE);
  // And on the second.
  ClientSink second;
  second.fail_at = 1;
  const bool ok_second = s.send(id, client_sink, &second);
  CHECK(!ok_second && second.sent == 4096);
  CHECK(file_send_end(ok_second, second.send_failed, second.sent) == FileSendEnd::CLIENT_GONE);

  // The file cut short after its first piece: the read fails part way.
  char path[64];
  snprintf(path, sizeof(path), "%s/%08x.gif", g_dir.c_str(), (unsigned) id);
  CHECK(truncate(path, 4096 + 100) == 0);
  ClientSink part;
  const bool ok_part = s.send(id, client_sink, &part);
  CHECK(!ok_part && part.sent == 4096 && !part.send_failed);
  CHECK(file_send_end(ok_part, part.send_failed, part.sent) == FileSendEnd::UNREAD_PART);

  // The file gone: nothing read, nothing sent, an error reply.
  CHECK(unlink(path) == 0);
  ClientSink none;
  const bool ok_none = s.send(id, client_sink, &none);
  CHECK(!ok_none && none.sent == 0 && none.calls == 0);
  CHECK(file_send_end(ok_none, none.send_failed, none.sent) == FileSendEnd::UNREAD);
}

static void test_no_storage() {
  // A store that was never set up (a board with no storage area) refuses
  // everything without touching a file.
  MediaStore s;
  CHECK(!s.ready());
  s.begin(100);
  uint8_t byte = 0;
  s.append(&byte, 1);
  uint32_t id = 5;
  char err[128];
  CHECK(!s.commit("X", id, err, sizeof(err)));
  CHECK(std::strcmp(err, "This panel has no room set aside for a picture library.") == 0);
  // A short buffer gets a cut text, never more than it holds.
  char small[8];
  CHECK(!s.commit("X", id, small, sizeof(small)));
  CHECK(std::strcmp(small, "This pa") == 0);
  CHECK(id == 0);
  CHECK(!s.remove(1));
  CHECK(!s.rename(1, "Y"));
  Sink k;
  CHECK(!s.send(1, sink, &k));
  // A folder name too long for the store is refused.
  std::string long_dir(40, 'd');
  CHECK(!s.setup(long_dir.c_str(), area_space, png_check));
}

static std::string pic_name(uint32_t id, const char *ext = "gif") {
  char name[32];
  snprintf(name, sizeof(name), "%08x.%s", (unsigned) id, ext);
  return name;
}

static void put_file(const std::string &name, const char *text = "left over") {
  FILE *f = fopen((g_dir + "/" + name).c_str(), "wb");
  fputs(text, f);
  fclose(f);
}

// A library of two pictures, A (GIF) and B (PNG), and a stray file no list
// names: the setup the index.bad tests start from.
static void two_pictures(uint32_t &ia, uint32_t &ib, std::string &stray) {
  wipe_dir();
  std::vector<uint8_t> a = load("box_d2.gif"), b = load("blue.png");
  MediaStore s;
  s.setup(g_dir.c_str(), area_space, png_check);
  upload(s, a, "A", ia);
  upload(s, b, "B", ib);
  stray = pic_name(ib + 7);
}

static void test_set_aside_index_back() {
  uint32_t ia = 0, ib = 0;
  std::string stray;
  // An index an earlier start set aside, with none in its place: the next
  // start puts it back, with every picture, name and order.
  two_pictures(ia, ib, stray);
  CHECK(rename((g_dir + "/index.bin").c_str(), (g_dir + "/index.bad").c_str()) == 0);
  put_file(stray);
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    std::vector<LibItem> l = listed(s);
    CHECK(l.size() == 2);
    if (l.size() == 2)
      CHECK(l[0].id == ia && std::strcmp(l[0].name, "A") == 0 && l[1].id == ib && std::strcmp(l[1].name, "B") == 0);
    CHECK(exists("index.bin") && !exists("index.bad"));
    // With the list back, a file it doesn't name goes.
    CHECK(!exists(stray) && exists(pic_name(ia)) && exists(pic_name(ib, "png")));
    // The next picture's id is past every id the set-aside index gave out.
    uint32_t id = 0;
    std::vector<uint8_t> c = load("still.gif");
    CHECK(upload(s, c, "C", id) == "");
    CHECK(id > ib);
  }
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 3);
  }

  // The whole way round: one start where the index won't open sets it
  // aside, and the start after, with the error gone, takes it back.
  // (Root opens a file of mode 000, so this part needs another user.)
  if (geteuid() != 0) {
    two_pictures(ia, ib, stray);
    CHECK(chmod((g_dir + "/index.bin").c_str(), 0) == 0);
    {
      MediaStore s;
      CHECK(s.setup(g_dir.c_str(), area_space, png_check));
      CHECK(s.count() == 0 && exists("index.bad") && !exists("index.bin"));
    }
    {
      // Still unreadable: it stays set aside, the files with it.
      MediaStore s;
      CHECK(s.setup(g_dir.c_str(), area_space, png_check));
      CHECK(s.count() == 0 && exists("index.bad") && exists(pic_name(ia)) && exists(pic_name(ib, "png")));
    }
    CHECK(chmod((g_dir + "/index.bad").c_str(), 0644) == 0);
    {
      MediaStore s;
      CHECK(s.setup(g_dir.c_str(), area_space, png_check));
      CHECK(s.count() == 2 && exists("index.bin") && !exists("index.bad"));
      LibItem it;
      CHECK(s.find(ia, it) && s.find(ib, it));
    }
  }

  // A set-aside index this build can't read (a later release's) stays set
  // aside, start after start, with every picture file.
  two_pictures(ia, ib, stray);
  {
    FILE *f = fopen((g_dir + "/index.bin").c_str(), "r+b");
    LibIndexHead head{};
    CHECK(fread(&head, sizeof(head), 1, f) == 1);
    head.version = kLibIndexVersion + 1;
    fseek(f, 0, SEEK_SET);
    fwrite(&head, sizeof(head), 1, f);
    fclose(f);
  }
  for (int start = 0; start < 2; start++) {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 0 && exists("index.bad") && !exists("index.bin"));
    CHECK(exists(pic_name(ia)) && exists(pic_name(ib, "png")));
  }

  // A picture added on the start that set the list aside: the next start
  // joins the two lists, the older pictures first, and index.bad goes.
  if (geteuid() != 0) {
    two_pictures(ia, ib, stray);
    CHECK(chmod((g_dir + "/index.bin").c_str(), 0) == 0);
    uint32_t ic = 0;
    {
      MediaStore s;
      CHECK(s.setup(g_dir.c_str(), area_space, png_check));
      CHECK(s.count() == 0 && exists("index.bad"));
      std::vector<uint8_t> c = load("still.gif");
      CHECK(upload(s, c, "C", ic) == "");
    }
    CHECK(chmod((g_dir + "/index.bad").c_str(), 0644) == 0);
    put_file(stray);
    {
      MediaStore s;
      CHECK(s.setup(g_dir.c_str(), area_space, png_check));
      std::vector<LibItem> l = listed(s);
      CHECK(l.size() == 3);
      if (l.size() == 3)
        CHECK(l[0].id == ia && l[1].id == ib && l[2].id == ic && std::strcmp(l[2].name, "C") == 0);
      CHECK(!exists("index.bad") && !exists(stray));
    }
    {
      MediaStore s;
      s.setup(g_dir.c_str(), area_space, png_check);
      CHECK(s.count() == 3);
    }
  }

  // A copy of the list beside it, as a power cut between the joined list's
  // save and index.bad's removal leaves: nothing is listed twice, and a
  // picture deleted since doesn't come back.
  two_pictures(ia, ib, stray);
  {
    std::ifstream in(g_dir + "/index.bin", std::ios::binary);
    std::ofstream out(g_dir + "/index.bad", std::ios::binary);
    out << in.rdbuf();
  }
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 2 && !exists("index.bad"));
    CHECK(s.remove(ia));
  }
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 1);
  }

  // An older set-aside list that reads, when this start's index doesn't:
  // the older pictures are taken back and saved, and the new unread index
  // is what stays set aside.
  two_pictures(ia, ib, stray);
  CHECK(rename((g_dir + "/index.bin").c_str(), (g_dir + "/index.bad").c_str()) == 0);
  put_file("index.bin", "not an index");
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 2 && exists("index.bin") && exists("index.bad"));
  }
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 2 && exists("index.bad"));
    CHECK(exists(pic_name(ia)) && exists(pic_name(ib, "png")));
  }

  // A set-aside list cut short after its head never reads, so deleting the
  // last picture clears it like any damaged one.
  two_pictures(ia, ib, stray);
  CHECK(rename((g_dir + "/index.bin").c_str(), (g_dir + "/index.bad").c_str()) == 0);
  CHECK(truncate((g_dir + "/index.bad").c_str(), sizeof(LibIndexHead) + 8) == 0);
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 0 && exists("index.bad"));
    std::vector<uint8_t> c = load("still.gif");
    uint32_t ic = 0;
    CHECK(upload(s, c, "C", ic) == "");
    CHECK(s.remove(ic));
    CHECK(!exists("index.bad"));
  }
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(!exists(pic_name(ia)) && !exists(pic_name(ib, "png")));
  }

  // An index.bad whose lookup fails (a link to itself, ELOOP; on the panel
  // a flash read error) counts as kept: no stray sweep deletes its pictures.
  two_pictures(ia, ib, stray);
  CHECK(unlink((g_dir + "/index.bin").c_str()) == 0);
  CHECK(symlink("index.bad", (g_dir + "/index.bad").c_str()) == 0);
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 0);
    CHECK(exists(pic_name(ia)) && exists(pic_name(ib, "png")));
  }
  unlink((g_dir + "/index.bad").c_str());
}

static void test_set_aside_way_out() {
  // A set-aside index that never reads keeps its pictures' files out of
  // reach. Deleting every picture the list has removes it, and the next
  // start removes those files.
  uint32_t ia = 0, ib = 0;
  std::string stray;
  two_pictures(ia, ib, stray);
  put_file("index.bin", "not an index");
  std::vector<uint8_t> c = load("still.gif");
  uint32_t ic = 0, id = 0;
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 0 && exists("index.bad"));
    CHECK(upload(s, c, "C", ic) == "");
    CHECK(upload(s, c, "D", id) == "");
    // One of two deleted: the list isn't empty, so index.bad stays.
    CHECK(s.remove(ic));
    CHECK(exists("index.bad"));
  }
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 1 && exists(pic_name(ia)) && exists(pic_name(ib, "png")));
    CHECK(s.remove(id));
    CHECK(s.count() == 0 && !exists("index.bad"));
  }
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 0);
    CHECK(!exists(pic_name(ia)) && !exists(pic_name(ib, "png")));
    CHECK(files_in_dir() == 1);  // the index
  }
}

static void test_stat_error_keeps_picture() {
  // A picture whose file can't be looked up at start (here a link that
  // loops, ELOOP; on the panel a flash read error) stays listed, and that
  // start removes no strays: its file may still be there.
  uint32_t ia = 0, ib = 0;
  std::string stray;
  two_pictures(ia, ib, stray);
  const std::string a_path = g_dir + "/" + pic_name(ia);
  CHECK(rename(a_path.c_str(), (g_dir + "/a.keep").c_str()) == 0);
  CHECK(symlink(pic_name(ia).c_str(), a_path.c_str()) == 0);  // points at itself
  put_file(stray);
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 2);
    LibItem it;
    CHECK(s.find(ia, it) && s.find(ib, it));
    CHECK(exists(stray));
    struct stat st;
    CHECK(lstat(a_path.c_str(), &st) == 0);  // the unreadable file wasn't removed
  }
  // The error gone: the picture is there and the stray goes.
  CHECK(unlink(a_path.c_str()) == 0);
  CHECK(rename((g_dir + "/a.keep").c_str(), a_path.c_str()) == 0);
  {
    MediaStore s;
    CHECK(s.setup(g_dir.c_str(), area_space, png_check));
    CHECK(s.count() == 2 && !exists(stray));
    PsBytes file;
    LibItem a{};
    CHECK(s.try_find(ia, a) == 1 && s.read(a, file) && file.size() == load("box_d2.gif").size());
  }
  // A file that is gone, or a different size, still leaves the list.
  CHECK(unlink(a_path.c_str()) == 0);
  CHECK(truncate((g_dir + "/" + pic_name(ib, "png")).c_str(), 10) == 0);
  {
    MediaStore s;
    s.setup(g_dir.c_str(), area_space, png_check);
    CHECK(s.count() == 0);
  }
}

int main() {
  char tmpl[] = "/tmp/media_store_XXXXXX";
  const char *dir = mkdtemp(tmpl);
  if (dir == nullptr) {
    printf("FAIL couldn't make a folder\n");
    return 1;
  }
  g_dir = dir;
  test_names();
  test_fits();
  test_file_bytes();
  test_space_kept();
  test_space_recheck();
  test_check_limits();
  test_upload_list_send();
  test_refusals();
  test_rename_delete_restart();
  test_turns();
  test_rule_order();
  test_win();
  test_time();
  test_pin();
  test_morning();
  test_change();
  test_parse_rules();
  test_change_saved();
  test_page_time();
  test_play_reads();
  test_load_pieces();
  test_remove_many();
  test_try_lookups();
  test_delete_while_read();
  test_delete_race_and_other_errors();
  test_broken_upload();
  test_save_fails();
  test_strays();
  test_newer_index();
  test_index_not_set_aside();
  test_many_strays();
  test_set_aside_index_back();
  test_set_aside_way_out();
  test_stat_error_keeps_picture();
  test_file_send_end();
  test_no_storage();
  wipe_dir();
  rmdir(dir);
  printf("test_media_store: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
