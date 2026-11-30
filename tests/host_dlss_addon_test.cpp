// The DLSS add-on's install step (host/live/dlss_addon.h, K9 AA2) with no network and no NVIDIA file: a synthetic release (two small files in an in-memory "zip" served by a fake fetcher) is
// installed, refused for each way a file can be wrong (size, hash, entry, fetch, cancel), and left no trace; the launcher's step (`settle`) asks, installs or says why it did not; the pinned
// release's table is well formed; and the signature check fails for a file that is signed by someone else (a Windows DLL) and for one that is not there.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "check.h"
#include "host/live/dlss_addon.h"

int g_failures = 0;

using namespace kamata;
namespace fs = std::filesystem;
namespace dlss = kamata::host::dlss;

namespace {

void put16(std::vector<std::uint8_t>& v, std::uint32_t x) {
  v.push_back(static_cast<std::uint8_t>(x));
  v.push_back(static_cast<std::uint8_t>(x >> 8));
}
void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
  put16(v, x);
  put16(v, x >> 16);
}

// One zip entry as the release's local file header + data lays it out: method 8 (deflate) whose data is raw deflate of stored blocks, which a real inflater reads as it reads any other.
std::vector<std::uint8_t> entryOf(const std::string& path, const std::vector<std::uint8_t>& content) {
  std::vector<std::uint8_t> deflated = {0x01};   // one final stored block
  put16(deflated, static_cast<std::uint32_t>(content.size()));
  put16(deflated, ~static_cast<std::uint32_t>(content.size()) & 0xFFFFu);
  deflated.insert(deflated.end(), content.begin(), content.end());
  std::vector<std::uint8_t> e;
  put32(e, 0x04034b50u);
  put16(e, 20);
  put16(e, 0);
  put16(e, 8);
  put32(e, 0);   // time and date
  put32(e, 0);   // crc: not read
  put32(e, static_cast<std::uint32_t>(deflated.size()));
  put32(e, static_cast<std::uint32_t>(content.size()));
  put16(e, static_cast<std::uint32_t>(path.size()));
  put16(e, 0);
  e.insert(e.end(), path.begin(), path.end());
  e.insert(e.end(), deflated.begin(), deflated.end());
  return e;
}

// A release of two files in a zip made here. The strings the pins view must outlive the release.
struct Synthetic {
  std::vector<std::uint8_t> zip;
  std::vector<std::string> names, paths, hashes;
  dlss::Release release;
  explicit Synthetic(bool corruptHash = false, bool wrongSize = false) {
    names = {"one.dll", "two.dll"};
    paths = {"bin/x64/one.dll", "bin/x64/two.dll"};
    std::vector<std::vector<std::uint8_t>> contents = {{'f', 'i', 'r', 's', 't', 0, 1, 2, 3}, std::vector<std::uint8_t>(3000, 0x5A)};
    zip.assign(100, 0xEE);   // something before the first entry
    release.version = "synthetic 1";
    release.url = "https://github.com/none/none/releases/download/none/none.zip";
    release.checkSignature = false;
    for (std::size_t i = 0; i < 2; ++i) {
      const std::vector<std::uint8_t> entry = entryOf(paths[i], contents[i]);
      hashes.push_back(dlss::sha256Hex(contents[i]));
    }
    if (corruptHash) hashes[1][0] = hashes[1][0] == '0' ? '1' : '0';
    for (std::size_t i = 0; i < 2; ++i) {
      const std::vector<std::uint8_t> entry = entryOf(paths[i], contents[i]);
      dlss::FilePin pin;
      pin.name = names[i];
      pin.zipPath = paths[i];
      pin.offset = zip.size();
      pin.length = entry.size();
      pin.compressedSize = entry.size() - 30 - paths[i].size();
      pin.size = contents[i].size() + (wrongSize && i == 1 ? 1 : 0);
      pin.sha256 = hashes[i];
      release.files.push_back(pin);
      zip.insert(zip.end(), entry.begin(), entry.end());
    }
    zip.insert(zip.end(), 50, 0xDD);
    release.zipSize = zip.size();
  }
  dlss::Fetch fetcher(int failAt = -1, std::uint64_t* fetchedBytes = nullptr) const {
    return [this, failAt, fetchedBytes, calls = std::make_shared<int>(0)](std::uint64_t offset, std::uint64_t length, std::vector<std::uint8_t>& out, std::string& why,
                                                                          const std::function<bool(std::uint64_t)>& received) {
      if ((*calls)++ == failAt) return why = "the connection dropped", false;
      out.assign(zip.begin() + static_cast<std::ptrdiff_t>(offset), zip.begin() + static_cast<std::ptrdiff_t>(offset + length));
      if (fetchedBytes) *fetchedBytes += length;
      return received(length) || (why = "cancelled", false);
    };
  }
};

fs::path scratch(const char* name) {
  const fs::path dir = fs::temp_directory_path() / (std::string("kamata_dlss_test_") + name);
  std::error_code ec;
  fs::remove_all(dir, ec);
  return dir;
}

bool noTrace(const fs::path& dir) {
  std::error_code ec;
  if (!fs::exists(dir, ec)) return true;
  return fs::is_empty(dir, ec) && !ec;
}

void installs() {
  const Synthetic zip;
  const fs::path dir = scratch("ok");
  std::uint64_t fetched = 0;
  CHECK(!dlss::installed(dir, zip.release));
  const dlss::Result r = dlss::install(dir, zip.release, zip.fetcher(-1, &fetched), {});
  CHECK(r.status == dlss::Result::Status::ok);
  CHECK(dlss::installed(dir, zip.release));
  CHECK(fetched == dlss::downloadBytes(zip.release));   // only the two entries, not the whole zip
  CHECK(!fs::exists(dir / ".download"));
  fs::remove_all(dir);
}

void refusals() {
  {   // a pin whose hash is wrong for the file that arrives: nothing is kept, the staging folder is gone
    const Synthetic zip(true);
    const fs::path dir = scratch("hash");
    const dlss::Result r = dlss::install(dir, zip.release, zip.fetcher(), {});
    CHECK(r.status == dlss::Result::Status::failed && r.message.find("SHA-256") != std::string::npos);
    CHECK(!dlss::installed(dir, zip.release) && noTrace(dir));
    fs::remove_all(dir);
  }
  {   // a pinned size that is not the inflated size
    const Synthetic zip(false, true);
    const fs::path dir = scratch("size");
    const dlss::Result r = dlss::install(dir, zip.release, zip.fetcher(), {});
    CHECK(r.status == dlss::Result::Status::failed && r.message.find("pinned size") != std::string::npos);
    CHECK(noTrace(dir));
    fs::remove_all(dir);
  }
  {   // an entry that is not the pinned file's (another name in the zip at that offset)
    Synthetic zip;
    zip.release.files[0].zipPath = "bin/x64/other.dll";
    const fs::path dir = scratch("entry");
    const dlss::Result r = dlss::install(dir, zip.release, zip.fetcher(), {});
    CHECK(r.status == dlss::Result::Status::failed && r.message.find("not the pinned one") != std::string::npos);
    CHECK(noTrace(dir));
    fs::remove_all(dir);
  }
  {   // the connection dropping at the second file: the first is not kept either
    const Synthetic zip;
    const fs::path dir = scratch("drop");
    const dlss::Result r = dlss::install(dir, zip.release, zip.fetcher(1), {});
    CHECK(r.status == dlss::Result::Status::failed && r.message.find("dropped") != std::string::npos);
    CHECK(noTrace(dir));
    fs::remove_all(dir);
  }
  {   // a cancel from the progress callback
    const Synthetic zip;
    const fs::path dir = scratch("cancel");
    int calls = 0;
    const dlss::Result r = dlss::install(dir, zip.release, zip.fetcher(), [&](const dlss::Progress&) { return ++calls < 3; });
    CHECK(r.status == dlss::Result::Status::cancelled && noTrace(dir));
    fs::remove_all(dir);
  }
  {   // files that are already there stay when an install fails
    const Synthetic bad(true);
    const fs::path dir = scratch("keep");
    fs::create_directories(dir);
    {
      std::ofstream old(dir / "one.dll", std::ios::binary);
      old << "old";
    }
    CHECK(dlss::install(dir, bad.release, bad.fetcher(), {}).status == dlss::Result::Status::failed);
    std::string text;
    {
      std::ifstream in(dir / "one.dll", std::ios::binary);
      text.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    CHECK(text == "old" && !fs::exists(dir / ".download"));
    fs::remove_all(dir);
  }
}

void theLaunchersStep() {
  const Synthetic zip;
  int asked = 0;
  const auto yes = [&](const std::string& title, const std::string& text) {
    ++asked;
    CHECK(title.find("DLSS") != std::string::npos && text.find("licence") != std::string::npos && text.find("TAA") != std::string::npos);
    return true;
  };
  const auto no = [&](const std::string&, const std::string&) {
    ++asked;
    return false;
  };
  {   // the files are there: no question
    const fs::path dir = scratch("settle_ready");
    CHECK(dlss::install(dir, zip.release, zip.fetcher(), {}).status == dlss::Result::Status::ok);
    const dlss::Step step = dlss::settle(dir, zip.release, zip.fetcher(), yes, true);
    CHECK(step.ready && step.note.empty() && asked == 0);
    fs::remove_all(dir);
  }
  {   // no NVIDIA adapter: no question, the reason
    const fs::path dir = scratch("settle_none");
    const dlss::Step step = dlss::settle(dir, zip.release, zip.fetcher(), yes, false);
    CHECK(!step.ready && step.note.find("NVIDIA") != std::string::npos && asked == 0 && noTrace(dir));
  }
  {   // no: nothing is fetched
    const fs::path dir = scratch("settle_no");
    std::uint64_t fetched = 0;
    const dlss::Step step = dlss::settle(dir, zip.release, zip.fetcher(-1, &fetched), no, true);
    CHECK(!step.ready && step.note.find("TAA") != std::string::npos && fetched == 0 && asked == 1 && noTrace(dir));
  }
  {   // yes: installed
    const fs::path dir = scratch("settle_yes");
    const dlss::Step step = dlss::settle(dir, zip.release, zip.fetcher(), yes, true);
    CHECK(step.ready && dlss::installed(dir, zip.release) && asked == 2);
    fs::remove_all(dir);
  }
  {   // yes, then the download fails: the TAA, with the reason, and no files
    const fs::path dir = scratch("settle_fail");
    const dlss::Step step = dlss::settle(dir, zip.release, zip.fetcher(0), yes, true);
    CHECK(!step.ready && step.note.find("dropped") != std::string::npos && step.note.find("TAA") != std::string::npos && noTrace(dir));
    fs::remove_all(dir);
  }
}

void verifiedAndTrusted() {
  const Synthetic zip;
  const fs::path dir = scratch("verified");
  CHECK(dlss::install(dir, zip.release, zip.fetcher(), {}).status == dlss::Result::Status::ok);
  CHECK(dlss::verified(dir, zip.release));
  {   // one byte of a file changed after the install (the same size): the sizes still pass, the hash does not
    std::fstream f(dir / "one.dll", std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(2);
    f.put('X');
  }
  CHECK(dlss::installed(dir, zip.release) && !dlss::verified(dir, zip.release));
  fs::remove_all(dir);
  // The hosts a download may come from and be redirected to: the release assets' and https only.
  CHECK(dlss::trustedUrl("https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/x.zip"));
  CHECK(dlss::trustedUrl("https://objects.githubusercontent.com/github-production-release-asset/x"));
  CHECK(dlss::trustedUrl("https://release-assets.githubusercontent.com/x"));
  CHECK(!dlss::trustedUrl("http://github.com/x"));                          // not https
  CHECK(!dlss::trustedUrl("https://evil.example.com/x"));                   // a foreign host
  CHECK(!dlss::trustedUrl("https://raw.githubusercontent.com/x"));          // another githubusercontent.com name
  CHECK(!dlss::trustedUrl("https://github.com.evil.example/x"));            // a host that only starts with a trusted one
  CHECK(!dlss::trustedUrl("ftp://github.com/x") && !dlss::trustedUrl("not a url"));
}

// The install is all or nothing: the third move fails (a fake file operation, std::filesystem's rename), and the files moved before it are put back, the old ones are intact and nothing is left.
class FailingOps final : public dlss::FileOps {
 public:
  explicit FailingOps(int failAt) : failAt_(failAt) {}
  bool move(const fs::path& from, const fs::path& to, bool replace, std::string& why) const override {
    if (calls_++ == failAt_) return why = "scripted failure", false;
    std::error_code ec;
    if (replace && fs::exists(to, ec)) fs::remove(to, ec);
    fs::rename(from, to, ec);
    if (ec) return why = ec.message(), false;
    return true;
  }
  int calls() const { return calls_; }

 private:
  int failAt_;
  mutable int calls_ = 0;
};

std::string slurp(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void installIsAllOrNothing() {
  const Synthetic zip;
  for (int failAt = 0; failAt < 4; ++failAt) {   // every move of the stage in turn: aside one, in one, aside two, in two
    const fs::path dir = scratch("atomic");
    fs::create_directories(dir);
    { std::ofstream a(dir / "one.dll", std::ios::binary); a << "old one"; }
    { std::ofstream a(dir / "two.dll", std::ios::binary); a << "old two"; }
    const FailingOps ops(failAt);
    const dlss::Result r = dlss::install(dir, zip.release, zip.fetcher(), {}, ops);
    CHECK(r.status == dlss::Result::Status::failed && r.message.find("scripted failure") != std::string::npos);
    CHECK(slurp(dir / "one.dll") == "old one" && slurp(dir / "two.dll") == "old two");
    CHECK(!fs::exists(dir / ".old") && !fs::exists(dir / ".download"));
    fs::remove_all(dir);
  }
  const fs::path dir = scratch("atomic_ok");   // and with no failure the old files are replaced and nothing is left aside
  fs::create_directories(dir);
  { std::ofstream a(dir / "one.dll", std::ios::binary); a << "old one"; }
  const FailingOps none(-1);
  CHECK(dlss::install(dir, zip.release, zip.fetcher(), {}, none).status == dlss::Result::Status::ok && dlss::verified(dir, zip.release) && !fs::exists(dir / ".old"));
  fs::remove_all(dir);
}

void thePinnedRelease() {
  const dlss::Release& r = dlss::pinnedRelease();
  CHECK(r.files.size() == 4 && r.checkSignature && r.zipSize == 276016170u);
  CHECK(r.url.starts_with("https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/"));
  for (const dlss::FilePin& pin : r.files) {
    CHECK(pin.sha256.size() == 64 && pin.offset + pin.length <= r.zipSize && pin.length >= 30 + pin.zipPath.size() + pin.compressedSize);
    CHECK(pin.zipPath.starts_with("bin/x64/") && pin.compressedSize < pin.size);
  }
  CHECK(dlss::downloadBytes(r) < 40u * 1024 * 1024);   // about 32 MB of 276: the range reads, not the whole zip
}

void theSignatureCheck() {
  std::string why;
  CHECK(!dlss::signedByNvidia(fs::path("C:/Windows/System32/kernel32.dll"), why) && why.find("not NVIDIA") != std::string::npos);   // signed, by Microsoft: refused
  why.clear();
  CHECK(!dlss::signedByNvidia(fs::path("C:/this/does/not/exist.dll"), why) && !why.empty());
  // The SHA-256 is the standard one.
  const std::string abc = "abc";
  CHECK(dlss::sha256Hex(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(abc.data()), abc.size())) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

}  // namespace

int main() {
  installs();
  std::fprintf(stderr, "installs done\n");
  refusals();
  std::fprintf(stderr, "refusals done\n");
  theLaunchersStep();
  std::fprintf(stderr, "step done\n");
  verifiedAndTrusted();
  installIsAllOrNothing();
  thePinnedRelease();
  theSignatureCheck();
  std::printf(g_failures == 0 ? "host_dlss_addon: ok\n" : "host_dlss_addon: FAILED\n");
  return g_failures == 0 ? 0 : 1;
}
