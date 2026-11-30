// The file systems of the assets layer over made-up data: ISO 9660 over an image built here, folders and the layers of mods over
// them, the archive over files in memory, and the refusals of the CHD reader. No byte of the game is in it.
#include <cstdint>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/archive_survey.h"
#include "assets/chd_sector_reader.h"
#include "assets/directory_file_system.h"
#include "assets/disc_volume.h"
#include "assets/iso9660.h"
#include "assets/layered_file_system.h"
#include "assets/path.h"
#include "assets/r5_archive.h"
#include "assets/r5_compression.h"
#include "assets_test_support.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::assets::test;

int g_failures = 0;

namespace {

namespace fs = std::filesystem;

std::vector<std::uint8_t> bytesOf(const std::string& text) { return {text.begin(), text.end()}; }

void put32(std::vector<std::uint8_t>& image, std::size_t at, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    image[at + i] = static_cast<std::uint8_t>(value >> (8 * i));  // the little-endian half
    image[at + 4 + i] = static_cast<std::uint8_t>(value >> (24 - 8 * i));  // the big-endian half
  }
}

// One directory record at `at` (a byte offset in the image); returns its length.
std::size_t putRecord(std::vector<std::uint8_t>& image, std::size_t at, const std::string& name, std::uint8_t flags, std::uint32_t sector,
                      std::uint32_t bytes) {
  const std::size_t length = (33 + name.size() + 1) & ~std::size_t{1};
  image[at] = static_cast<std::uint8_t>(length);
  put32(image, at + 2, sector);
  put32(image, at + 10, bytes);
  image[at + 25] = flags;
  image[at + 32] = static_cast<std::uint8_t>(name.size());
  for (std::size_t i = 0; i < name.size(); ++i) image[at + 33 + i] = static_cast<std::uint8_t>(name[i]);
  return length;
}

constexpr std::size_t kSector = kSectorBytes;

// A 24-sector image: the descriptor at 16, the root at 18 (SYSTEM.CNF, NOEXT., SUB), SUB at 19 (A.BIN of 3000 bytes in 21 and 22).
std::vector<std::uint8_t> isoImage() {
  std::vector<std::uint8_t> image(24 * kSector, 0);
  const std::size_t pvd = 16 * kSector;
  image[pvd] = 1;
  for (int i = 0; i < 5; ++i) image[pvd + 1 + i] = static_cast<std::uint8_t>("CD001"[i]);
  image[pvd + 6] = 1;
  image[pvd + 128] = 0x00;
  image[pvd + 129] = 0x08;  // blocks of 2,048
  putRecord(image, pvd + 156, std::string(1, '\0'), 0x02, 18, kSector);

  std::size_t at = 18 * kSector;
  at += putRecord(image, at, std::string(1, '\0'), 0x02, 18, kSector);
  at += putRecord(image, at, std::string(1, '\1'), 0x02, 18, kSector);
  at += putRecord(image, at, "SYSTEM.CNF;1", 0, 20, 11);
  at += putRecord(image, at, "NOEXT.;1", 0, 23, 5);
  putRecord(image, at, "SUB", 0x02, 19, kSector);

  at = 19 * kSector;
  at += putRecord(image, at, std::string(1, '\0'), 0x02, 19, kSector);
  at += putRecord(image, at, std::string(1, '\1'), 0x02, 18, kSector);
  putRecord(image, at, "A.BIN;1", 0, 21, 3000);

  const std::string cnf = "BOOT2 = X\r\n";
  std::copy(cnf.begin(), cnf.end(), image.begin() + 20 * kSector);
  for (std::size_t i = 0; i < 3000; ++i) image[21 * kSector + i] = static_cast<std::uint8_t>(i % 251);
  const std::string tiny = "HELLO";
  std::copy(tiny.begin(), tiny.end(), image.begin() + 23 * kSector);
  return image;
}

core::Outcome<std::unique_ptr<FileSystem>> openImage(std::vector<std::uint8_t> image) {
  return openIso9660(std::make_unique<MemorySectors>(std::move(image)));
}

bool failureHas(const std::string& error, const char* wanted) {
  if (error.find(wanted) == std::string::npos) std::printf("  error was: %s\n", error.c_str());
  return error.find(wanted) != std::string::npos;
}

}  // namespace

static void test_iso_tree_and_reads() {
  auto opened = openImage(isoImage());
  CHECK(opened.ok());
  if (!opened.ok()) return;
  FileSystem& iso = *opened.value;

  const auto root = iso.list("");
  CHECK(root.ok() && root.value.size() == 3);
  if (root.ok() && root.value.size() == 3) {
    CHECK(root.value[0].name == "NOEXT" && root.value[1].name == "SUB" && root.value[2].name == "SYSTEM.CNF");  // sorted, version and dot gone
    CHECK(root.value[1].info.isDirectory && root.value[2].info.size == 11);
  }
  CHECK(iso.list("/").ok() && iso.list("sub").ok() && iso.list("sub").value.size() == 1);
  CHECK(!iso.list("SYSTEM.CNF").ok() && !iso.list("nothing").ok());

  const auto cnf = iso.stat("system.cnf");  // case does not matter
  CHECK(cnf.ok() && cnf.value && !cnf.value->isDirectory && cnf.value->size == 11);
  const auto sub = iso.stat("SUB");
  CHECK(sub.ok() && sub.value && sub.value->isDirectory);
  CHECK(iso.stat("NOPE").ok() && !iso.stat("NOPE").value);
  CHECK(!iso.stat("../x").ok());

  const auto whole = readWholeFile(iso, "Sub\\a.bin");
  CHECK(whole.ok() && whole.value.size() == 3000 && whole.value[0] == 0 && whole.value[2999] == 2999 % 251);
  // A range that starts inside one sector and ends inside the next.
  std::vector<std::uint8_t> range(20);
  CHECK(iso.read("SUB/A.BIN", 2040, range).ok() && iso.read("SUB/A.BIN", 2040, range).value == 20);
  bool same = true;
  for (std::size_t i = 0; i < 20; ++i) same = same && range[i] == static_cast<std::uint8_t>((2040 + i) % 251);
  CHECK(same);
  // A range past the end of the file is cut to the file; at the end it is empty; beyond the end it fails.
  std::vector<std::uint8_t> tail(50);
  CHECK(iso.read("SUB/A.BIN", 2990, tail).ok() && iso.read("SUB/A.BIN", 2990, tail).value == 10);
  CHECK(iso.read("SUB/A.BIN", 3000, tail).ok() && iso.read("SUB/A.BIN", 3000, tail).value == 0);
  CHECK(!iso.read("SUB/A.BIN", 3001, tail).ok());
  CHECK(!iso.read("SUB", 0, tail).ok() && !iso.read("NOPE", 0, tail).ok());
  CHECK(readWholeFile(iso, "noext").value == bytesOf("HELLO"));
  CHECK(fileSizeOf(iso, "SUB").error.find("directory") != std::string::npos);
}

static void test_iso_refusals() {
  CHECK(failureHas(openImage(std::vector<std::uint8_t>(24 * kSector, 0)).error, "no ISO 9660"));

  auto blocks = isoImage();
  blocks[16 * kSector + 129] = 0x02;  // blocks of 512
  CHECK(failureHas(openImage(blocks).error, "blocks of 512"));

  auto loop = isoImage();
  putRecord(loop, 19 * kSector + 34 + 34 + 40, "LOOP", 0x02, 19, kSector);  // a directory inside SUB that is SUB
  CHECK(failureHas(openImage(loop).error, "its own ancestor"));

  auto crossing = isoImage();
  crossing[18 * kSector + 192] = 40;  // a record after SUB whose name (250 bytes) is longer than the record
  crossing[18 * kSector + 192 + 32] = 250;
  CHECK(failureHas(openImage(crossing).error, "does not fit its sector"));

  auto extents = isoImage();
  extents[18 * kSector + 34 + 34 + 25] = 0x80;  // SYSTEM.CNF continues in another extent
  CHECK(failureHas(openImage(extents).error, "several extents"));

  auto twice = isoImage();
  putRecord(twice, 19 * kSector + 34 + 34 + 40, "a.bin;2", 0, 21, 100);
  CHECK(failureHas(openImage(twice).error, "listed twice"));

  auto small = isoImage();
  small.resize(19 * kSector);  // the image ends before SUB
  CHECK(!openImage(small).ok());
}

namespace {

// A folder name no other run of the tests shares (two presets may run ctest at once).
fs::path uniqueFolder(const std::string& name) {
  return fs::temp_directory_path() / (name + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
}

struct Folders {
  fs::path base = uniqueFolder("kamata_assets_files_test");
  Folders() {
    fs::remove_all(base);
    fs::create_directories(base / "disc" / "sub");
    fs::create_directories(base / "mod1");
    fs::create_directories(base / "mod2");
    write(base / "disc" / "a.txt", "disc");
    write(base / "disc" / "B.bin", "bb");
    write(base / "disc" / "sub" / "c.txt", "ccc");
    write(base / "mod1" / "A.TXT", "mod1");
    write(base / "mod1" / "new.txt", "n1");
    write(base / "mod2" / "a.txt", "mod2");
    write(base / "mod2" / "other.txt", "o2");
  }
  ~Folders() { fs::remove_all(base); }
  static void write(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
  }
};

std::string textOf(FileSystem& files, const char* path) {
  const auto bytes = readWholeFile(files, path);
  return std::string(bytes.value.begin(), bytes.value.end());
}

// An executable and an archive of `count` entries held in memory: entry i holds a pattern of 1,500 + 700 * (i % 5) bytes, packed
// when i is odd. `starts` is where each entry starts in the archive file.
struct MemoryGame {
  std::vector<std::uint8_t> executable;
  std::vector<std::uint8_t> archive;
  std::vector<std::size_t> starts;
};

MemoryGame memoryGame(std::size_t count) {
  MemoryGame game;
  core::ByteWriter table;
  std::uint32_t sector = 0;
  for (std::size_t i = 0; i < count; ++i) {
    std::vector<std::uint8_t> data(1500 + 700 * (i % 5));
    for (std::size_t k = 0; k < data.size(); ++k) data[k] = static_cast<std::uint8_t>((k / (3 + i % 4)) * 7 + i);
    const std::vector<std::uint8_t> stored = i % 2 ? packR5(data, 10, 8) : data;
    const std::uint32_t sectors = static_cast<std::uint32_t>((stored.size() + kSector - 1) / kSector);
    table.u32(sector);
    table.u32(sectors);
    table.u32(static_cast<std::uint32_t>(stored.size()));
    table.u32(static_cast<std::uint32_t>(data.size()));
    game.starts.push_back(std::size_t{sector} * kSector);
    game.archive.resize(std::size_t{sector + sectors} * kSector, 0);
    std::copy(stored.begin(), stored.end(), game.archive.begin() + static_cast<std::ptrdiff_t>(game.starts.back()));
    sector += sectors;
  }
  for (std::uint32_t v : {sector, 0u, 0u, 0u}) table.u32(v);
  game.executable.assign(16, 0xEE);
  game.executable.insert(game.executable.end(), table.bytes().begin(), table.bytes().end());
  return game;
}

GameOpener openerOver(const MemoryGame& game, const ReleaseInfo& release) {
  return [&game, &release] {
    auto files = std::make_unique<MemoryFiles>();
    files->add("EXE", game.executable);
    files->add("ARC.BIN", game.archive);
    return GameFiles::fromFiles(std::move(files), release);
  };
}

}  // namespace

static void test_directory_file_system() {
  Folders folders;
  CHECK(!openDirectory(folders.base / "missing").ok());
  CHECK(!openDirectory(folders.base / "disc" / "a.txt").ok());  // a file is not a folder

  auto opened = openDirectory(folders.base / "disc");
  CHECK(opened.ok());
  if (!opened.ok()) return;
  FileSystem& dir = *opened.value;
  CHECK(textOf(dir, "A.TXT") == "disc" && textOf(dir, "SUB/C.TXT") == "ccc");
  const auto listing = dir.list("");
  CHECK(listing.ok() && listing.value.size() == 3);
  if (listing.ok() && listing.value.size() == 3) {
    CHECK(listing.value[0].name == "a.txt" && listing.value[1].name == "B.bin" && listing.value[2].name == "sub");  // sorted with case folded
    CHECK(listing.value[2].info.isDirectory && listing.value[1].info.size == 2);
  }
  CHECK(dir.stat("nothing").ok() && !dir.stat("nothing").value);
  CHECK(!dir.stat("sub/../a.txt").ok());  // a path never leaves the root
  std::vector<std::uint8_t> out(10);
  CHECK(dir.read("a.txt", 1, out).value == 3 && dir.read("a.txt", 4, out).value == 0 && !dir.read("a.txt", 5, out).ok());
  CHECK(!dir.read("sub", 0, out).ok() && !dir.read("nothing", 0, out).ok());
  CHECK(!dir.list("a.txt").ok());
}

static void test_layers_over_the_disc() {
  Folders folders;
  std::vector<std::unique_ptr<FileSystem>> mods;
  mods.push_back(std::move(openDirectory(folders.base / "mod1").value));
  mods.push_back(std::move(openDirectory(folders.base / "mod2").value));
  auto layered = makeLayeredFileSystem(std::move(openDirectory(folders.base / "disc").value), std::move(mods));

  CHECK(textOf(*layered, "a.txt") == "mod1");  // the first mod shadows the second and the disc
  CHECK(textOf(*layered, "b.bin") == "bb");    // untouched files come from the disc
  CHECK(textOf(*layered, "new.txt") == "n1" && textOf(*layered, "other.txt") == "o2");
  CHECK(textOf(*layered, "sub/c.txt") == "ccc");
  const auto info = layered->stat("a.txt");
  CHECK(info.ok() && info.value && info.value->size == 4);  // the size is the mod's, not the disc's
  CHECK(layered->stat("nothing").ok() && !layered->stat("nothing").value);
  CHECK(!layered->read("nothing", 0, std::span<std::uint8_t>()).ok());

  const auto listing = layered->list("");
  CHECK(listing.ok() && listing.value.size() == 5);  // a.txt, B.bin, new.txt, other.txt, sub: each name once
  if (listing.ok() && listing.value.size() == 5) {
    CHECK(listing.value[0].name == "A.TXT" && listing.value[0].info.size == 4);  // the first layer's spelling
    CHECK(listing.value[4].name == "sub");
  }
  CHECK(!layered->list("nothing").ok());

  // With no mods the layers are the disc alone.
  auto bare = makeLayeredFileSystem(std::move(openDirectory(folders.base / "disc").value), {});
  CHECK(textOf(*bare, "a.txt") == "disc");
}

static void test_archive_over_files_in_memory() {
  // Entry 0 stored in sector 0, entry 1 compressed in sectors 1 and 2, entry 2 beyond the end of the archive file.
  std::vector<std::uint8_t> original(3000);
  for (std::size_t i = 0; i < original.size(); ++i) original[i] = static_cast<std::uint8_t>(i / 5 % 7 + (i % 11 == 0 ? i : 0));
  const auto packed = packR5(original, 10, 8);
  const std::uint32_t packedSectors = static_cast<std::uint32_t>((packed.size() + kSector - 1) / kSector);

  core::ByteWriter table;
  const std::uint32_t entries[][4] = {{0, 1, 5, 5},
                                      {1, packedSectors, static_cast<std::uint32_t>(packed.size()), 3000},
                                      {1 + packedSectors, 1, 100, 100},
                                      {2 + packedSectors, 0, 0, 0}};
  std::vector<std::uint8_t> executable(16, 0xEE);  // something before the table
  for (const auto& e : entries) {
    for (std::uint32_t v : e) table.u32(v);
  }
  executable.insert(executable.end(), table.bytes().begin(), table.bytes().end());

  std::vector<std::uint8_t> archive((1 + packedSectors) * kSector, 0);
  std::copy_n("HELLO", 5, archive.begin());
  std::copy(packed.begin(), packed.end(), archive.begin() + kSector);

  MemoryFiles files;
  files.add("EXE", executable);
  files.add("ARC.BIN", archive);
  const ReleaseInfo release{"test", "EXE", "ARC.BIN", 16, 3};

  auto opened = R5Archive::open(files, release);
  CHECK(opened.ok());
  if (!opened.ok()) return;
  R5Archive& arc = *opened.value;
  CHECK(arc.table().entries.size() == 3 && arc.table().endSector == 2 + packedSectors);
  CHECK(arc.entry(1).ok() && arc.entry(1).value.unpackedBytes == 3000 && arc.entry(1).value.compressed() && !arc.entry(0).value.compressed());
  CHECK(failureHas(arc.entry(3).error, "not in the table"));

  CHECK(arc.checkLocated(0).ok() && arc.checkLocated(1).ok());
  CHECK(failureHas(arc.checkLocated(2).error, "past the end"));
  CHECK(failureHas(arc.checkLocated(3).error, "not in the table"));

  CHECK(arc.readUnpacked(0).ok() && arc.readUnpacked(0).value == bytesOf("HELLO"));  // stored entries come back as they are
  CHECK(arc.readStored(1).ok() && arc.readStored(1).value == packed);
  CHECK(arc.readUnpacked(1).ok() && arc.readUnpacked(1).value == original);
  CHECK(!arc.readUnpacked(2).ok() && !arc.readUnpacked(3).ok());

  std::vector<std::uint8_t> range(3);
  CHECK(arc.readRange(0, 1, range).ok() && range == bytesOf("ELL"));
  CHECK(failureHas(arc.readRange(0, 3, range).error, "goes past"));
  CHECK(failureHas(arc.readRange(1, 0, range).error, "is compressed"));  // a range of a packed entry is not a range of the entry

  // A damaged stream is named by its entry.
  archive[kSector + 12] ^= 0xFF;
  MemoryFiles damaged;
  damaged.add("EXE", executable);
  damaged.add("ARC.BIN", archive);
  auto again = R5Archive::open(damaged, release);
  CHECK(again.ok());
  if (again.ok()) {
    const auto bad = again.value->readUnpacked(1);
    CHECK(!bad.ok() && bad.error.find("entry 1:") == 0);
  }

  // The wrong executable or archive fails by name.
  MemoryFiles wrong;
  wrong.add("EXE", std::vector<std::uint8_t>(20, 0));
  CHECK(failureHas(R5Archive::open(wrong, release).error, "archive table in EXE"));
  MemoryFiles noArchive;
  noArchive.add("EXE", executable);
  CHECK(failureHas(R5Archive::open(noArchive, release).error, "ARC.BIN"));
  MemoryFiles garbage;
  garbage.add("EXE", std::vector<std::uint8_t>(16 + 4 * 16, 0xFF));
  CHECK(failureHas(R5Archive::open(garbage, release).error, "EXE:"));
}

static void test_chd_reader_refusals() {
  const fs::path base = uniqueFolder("kamata_assets_chd_test");
  fs::remove_all(base);
  fs::create_directories(base);

  CHECK(failureHas(openChdSectorReader(base / "missing.chd").error, "cannot open"));
  // A file that is not a CHD, under a name with a character outside ASCII: it opens (the failure is about its contents).
  const fs::path junk = base / fs::path(u8"junk-\u00e9.chd");
  const fs::path kanji = base / fs::path(u8"junk-\u30b8\u30e3.chd");  // outside the system code page of a Western Windows
  Folders::write(kanji, std::string(4096, 'x'));
  const auto refused = openChdSectorReader(kanji);
  CHECK(failureHas(refused.error, "not a CHD") && failureHas(refused.error, "junk-"));
  CHECK(failureHas(openDiscVolume(kanji).error, "not a CHD"));
  Folders::write(junk, std::string(4096, 'x'));
  CHECK(failureHas(openChdSectorReader(junk).error, "not a CHD"));
  Folders::write(base / "empty.chd", "");
  CHECK(failureHas(openChdSectorReader(base / "empty.chd").error, "not a CHD"));
  // A disc path that is neither a folder nor a CHD is refused with its path.
  CHECK(failureHas(openDiscVolume(junk).error, "junk-"));
  CHECK(openDiscVolume(base).ok());  // a folder is a disc

  fs::remove_all(base);
}

// A made-up disc where names collide or lie: a directory twice, a file and a directory, a name with a colon, an extent outside the
// image and one that would wrap a 32-bit sector number.
static void test_iso_names_and_extents() {
  const std::size_t third = 19 * kSector + 34 + 34 + 40;  // the byte after the three records of SUB

  const std::size_t afterRoot = 18 * kSector + 192;  // the byte after the five records of the root

  auto twoDirectories = isoImage();
  putRecord(twoDirectories, afterRoot, "sub", 0x02, 19, kSector);  // a second directory named like SUB, folded
  CHECK(!openImage(twoDirectories).ok());

  auto fileAndDirectory = isoImage();
  putRecord(fileAndDirectory, afterRoot, "NOEXT", 0x02, 19, kSector);  // a directory with the name of a file of the root
  CHECK(failureHas(openImage(fileAndDirectory).error, "has the name of another"));

  auto colon = isoImage();
  putRecord(colon, third, "C:X;1", 0, 21, 10);
  CHECK(failureHas(openImage(colon).error, "is not a name"));

  auto outside = isoImage();
  putRecord(outside, third, "BIG;1", 0, 21, 100000);  // 49 sectors from sector 21 in an image of 24
  CHECK(failureHas(openImage(outside).error, "outside the image"));

  auto wrapping = isoImage();
  putRecord(wrapping, third, "WRAP;1", 0, 0xFFFFFFFFu, 4096);  // sectors 4294967295 and 0 if the sum wrapped
  CHECK(failureHas(openImage(wrapping).error, "outside the image"));
}

// A file in a mod over a directory of the disc hides the whole directory, in every call; a directory over a file hides the file.
static void test_a_file_and_a_directory_of_one_name() {
  Folders folders;
  fs::create_directories(folders.base / "disc" / "data");
  Folders::write(folders.base / "disc" / "data" / "x.txt", "x");
  Folders::write(folders.base / "mod1" / "data", "a file");

  std::vector<std::unique_ptr<FileSystem>> mods;
  mods.push_back(std::move(openDirectory(folders.base / "mod1").value));
  auto layered = makeLayeredFileSystem(std::move(openDirectory(folders.base / "disc").value), std::move(mods));
  const auto data = layered->stat("data");
  CHECK(data.ok() && data.value && !data.value->isDirectory);  // the mod's file
  CHECK(layered->stat("data/x.txt").ok() && !layered->stat("data/x.txt").value);  // nothing is below a file
  CHECK(!layered->list("data").ok());
  CHECK(!layered->read("data/x.txt", 0, std::span<std::uint8_t>()).ok());

  // The other way round: a directory in a mod and a file of the same name on the disc: the directory wins.
  fs::create_directories(folders.base / "mod2" / "sub");
  Folders::write(folders.base / "mod2" / "sub" / "z.txt", "z");
  Folders::write(folders.base / "disc" / "sub2", "a file on the disc");
  fs::create_directories(folders.base / "mod2" / "sub2");
  std::vector<std::unique_ptr<FileSystem>> mods2;
  mods2.push_back(std::move(openDirectory(folders.base / "mod2").value));
  auto other = makeLayeredFileSystem(std::move(openDirectory(folders.base / "disc").value), std::move(mods2));
  const auto sub = other->stat("sub2");
  CHECK(sub.ok() && sub.value && sub.value->isDirectory);
  CHECK(other->list("sub2").ok() && other->list("sub2").value.empty());
}

// Names outside the system code page are names like any other: listed, found, read.
static void test_names_outside_the_code_page() {
  Folders folders;
  const fs::path kanji = folders.base / "disc" / fs::path(u8"ジャ.txt");
  Folders::write(kanji, "kanji");
  auto opened = openDirectory(folders.base / "disc");
  CHECK(opened.ok());
  if (!opened.ok()) return;
  const auto listing = opened.value->list("");
  CHECK(listing.ok() && listing.value.size() == 4);
  const std::string name = pathText(kanji.filename());
  CHECK(readWholeFile(*opened.value, name).ok() && readWholeFile(*opened.value, name).value == bytesOf("kanji"));
  CHECK(openDirectory(folders.base / fs::path(u8"ジャ-missing")).error.find("not a directory") != std::string::npos);
}


// The survey counts what is there and gives one digest whatever the thread count: it is the claim of the K2 gate, here over files
// made by the test so that it holds without the disc.
static void test_survey_is_the_same_for_every_thread_count() {
  static const ReleaseInfo release{"test", "EXE", "ARC.BIN", 16, 23};
  MemoryGame game = memoryGame(23);
  game.archive[game.starts[7] + 12] ^= 0xFF;  // damage the stream of entry 7 (odd: packed)
  const GameOpener open = openerOver(game, release);

  std::uint64_t digest = 0;
  for (unsigned threads : {1u, 2u, 7u, 40u}) {
    const auto survey = surveyArchive(open, threads);
    CHECK(survey.ok());
    if (!survey.ok()) continue;
    CHECK(survey.value.entries == 23 && survey.value.located == 23 && survey.value.compressed == 11);
    CHECK(survey.value.decoded == 10 && survey.value.readable == 22);  // entry 7 does not unpack
    CHECK(survey.value.problems.size() == 1 && survey.value.problems[0].find("entry 7:") == 0);
    if (threads == 1) digest = survey.value.digest;
    CHECK(survey.value.digest == digest && digest != 0);
  }
  CHECK(!surveyArchive([] { return core::Outcome<std::unique_ptr<GameFiles>>::failure("no game"); }, 4).ok());
}

static void test_survey_counts_an_entry_outside_the_file() {
  static const ReleaseInfo release{"test", "EXE", "ARC.BIN", 16, 6};
  MemoryGame game = memoryGame(6);
  game.archive.resize(game.starts[5]);  // the archive file ends before the last entry
  const auto survey = surveyArchive(openerOver(game, release), 3);
  CHECK(survey.ok() && survey.value.located == 5 && survey.value.readable == 5 && survey.value.problems.size() == 1);
}

int main() {
  test_iso_tree_and_reads();
  test_iso_refusals();
  test_directory_file_system();
  test_layers_over_the_disc();
  test_archive_over_files_in_memory();
  test_chd_reader_refusals();
  test_iso_names_and_extents();
  test_a_file_and_a_directory_of_one_name();
  test_names_outside_the_code_page();
  test_survey_is_the_same_for_every_thread_count();
  test_survey_counts_an_entry_outside_the_file();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("assets files: all checks passed\n");
  return 0;
}
