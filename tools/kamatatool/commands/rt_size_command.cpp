#include "commands/rt_size_command.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "command.h"
#include "commands/frame_source.h"
#include "load/disc_game.h"
#include "parse_number.h"
#include "render/execute/gpu_scene.h"
#include "render/frontend/prepare_scene.h"
#include "render/frontend/scene.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

namespace kamata::tool {
namespace {

constexpr unsigned kLiftThreads = 4;
constexpr std::uint64_t kAllocationGranule = 64 * 1024;   // a committed buffer's size is a multiple of this

struct Options {
  std::string disc, adapter;
  std::size_t course = 0;
  unsigned threads = kLiftThreads;
  unsigned instances = 300;
  unsigned iterations = 8;
  bool survey = false;
  bool debug = false;
};

bool parseOptions(std::span<const std::string_view> args, Options& o) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string a(args[i]);
    const bool hasValue = i + 1 < args.size();
    const std::string_view value = hasValue ? args[i + 1] : std::string_view();
    if (a == "--survey") o.survey = true;
    else if (a == "--debug") o.debug = true;
    else if (a == "--adapter" && hasValue) o.adapter = std::string(value), ++i;
    else if (a == "--course" && hasValue) { if (!parseWholeNumber(value, o.course)) return false; ++i; }
    else if (a == "--threads" && hasValue) { if (!parseWholeNumber(value, o.threads)) return false; ++i; }
    else if (a == "--instances" && hasValue) { if (!parseWholeNumber(value, o.instances)) return false; ++i; }
    else if (a == "--iterations" && hasValue) { if (!parseWholeNumber(value, o.iterations)) return false; ++i; }
    else if (o.disc.empty() && a.rfind("--", 0) != 0) o.disc = a;
    else return false;
  }
  return !o.disc.empty() && o.iterations > 0;
}

// What a ray tracer would do with a draw item's triangles: the hardware tests them as opaque; they need the ray query's say (an alpha test); or they are not geometry
// of the static scene's (a billboard is expanded in the vertex shader from its anchor, the glass is a redraw, a blended pass is no occluder).
enum class Kind : std::uint8_t { Opaque, AlphaTested, Blended, Billboard, Glass };
constexpr std::size_t kKinds = 5;
constexpr const char* kKindNames[kKinds] = {"opaque", "alpha-tested", "blended", "billboard", "glass"};

Kind kindOf(const render::Scene& scene, const render::MeshItem& item) {
  if (item.glass) return Kind::Glass;
  const render::Material& m = scene.materials[static_cast<std::size_t>(item.material)];
  if (m.billboard) return Kind::Billboard;
  if (m.state.output.blend.enabled) return Kind::Blended;
  if (m.state.output.alphaTest.enabled) return Kind::AlphaTested;
  return Kind::Opaque;
}

// A range of triangles of one scene mesh, the unit every grouping is made of.
struct Piece {
  std::uint32_t mesh = 0, firstIndex = 0, indexCount = 0;
  Kind kind = Kind::Opaque;
  std::uint32_t block = 0;   // the course block, or the part of a car or of the props
};

// `blendedIsSolid`: the models' draws (cars, props) carry the stream's source-over blend as their state although their pictures are opaque, so their blended items count as solid.
void addDraws(const render::Scene& scene, const render::MeshDraws& draws, std::uint32_t block, bool blendedIsSolid, std::vector<Piece>& out) {
  for (const render::MeshItem& item : draws.items) {
    if (item.indexCount < 3) continue;
    Kind kind = kindOf(scene, item);
    if (blendedIsSolid && kind == Kind::Blended) kind = Kind::Opaque;
    out.push_back({static_cast<std::uint32_t>(draws.mesh), item.firstIndex, item.indexCount, kind, block});
  }
}

std::vector<Piece> courseOf(const render::Scene& scene) {
  std::vector<Piece> pieces;
  for (std::size_t b = 0; b < scene.courseBlocks.size(); ++b)
    for (const render::MeshDraws& pass : scene.courseBlocks[b]) addDraws(scene, pass, static_cast<std::uint32_t>(b), false, pieces);
  return pieces;
}

std::vector<Piece> propsOf(const render::Scene& scene) {
  std::vector<Piece> pieces;
  for (std::size_t p = 0; p < scene.props.parts.size(); ++p) addDraws(scene, scene.props.parts[p], static_cast<std::uint32_t>(p), true, pieces);
  return pieces;
}

// The nearest level of detail of car `car`: the bodies' parts, one set of wheels (the hub-face stand-ins and the reflection piece draw the same surfaces again).
std::vector<Piece> carOf(const render::Scene& scene, std::size_t car) {
  std::vector<Piece> pieces;
  if (car >= scene.cars.size()) return pieces;
  const auto& parts = scene.cars[car].levels[0];
  for (std::size_t i = 0; i < parts.size(); ++i) {
    const render::SceneCarPart& part = parts[i];
    if (part.pass != render::SceneCarPartPass::Bodies || part.kind == render::SceneCarPartKind::HubFace || part.kind == render::SceneCarPartKind::EnvironmentPiece) continue;
    addDraws(scene, part.draws, static_cast<std::uint32_t>(i), true, pieces);
  }
  return pieces;
}

struct Census {
  std::uint64_t triangles[kKinds] = {};
  std::uint64_t total() const { std::uint64_t t = 0; for (std::uint64_t n : triangles) t += n; return t; }
};

Census censusOf(const std::vector<Piece>& pieces) {
  Census c;
  for (const Piece& p : pieces) c.triangles[static_cast<std::size_t>(p.kind)] += p.indexCount / 3;
  return c;
}

using GeometrySet = std::vector<rhi::TriangleGeometry>;

// The pieces of the wanted kinds as geometries of the scene's shared buffers, grouped by `key`: one set (one structure) per key value.
std::vector<GeometrySet> groupGeometry(const render::Scene& scene, const render::GpuScene& gpu, const std::vector<Piece>& pieces, const std::function<std::uint32_t(const Piece&)>& key) {
  std::map<std::uint32_t, GeometrySet> sets;
  for (const Piece& p : pieces) {
    if (p.kind != Kind::Opaque) continue;
    const render::MeshPlacement& place = gpu.meshes[p.mesh];
    rhi::TriangleGeometry g{gpu.vertices.get(), static_cast<std::uint32_t>(scene.meshes[p.mesh].vertices.size()), sizeof(render::SceneVertex), gpu.indices.get(), p.indexCount};
    g.vertexOffset = static_cast<std::uint64_t>(place.baseVertex) * sizeof(render::SceneVertex);
    g.indexOffset = (static_cast<std::uint64_t>(place.firstIndex) + p.firstIndex) * sizeof(std::uint32_t);
    sets[key(p)].push_back(g);
  }
  std::vector<GeometrySet> out;
  for (auto& entry : sets) out.push_back(std::move(entry.second));
  return out;
}

double medianOf(std::vector<double> v) {
  if (v.empty()) return 0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

struct Row {
  std::string name;
  std::size_t structures = 0, geometries = 0;
  std::uint64_t triangles = 0, prebuild = 0, scratch = 0, committed = 0, compacted = 0, compactedCommitted = 0;
  double buildMedianMs = 0, buildMinMs = 0, compactMs = 0;   // the GPU's (timestamps)
  double createMs = 0;                                       // the CPU's time to make the structures (prebuild sizes and the buffers), before any build
};

using Blas = std::vector<std::shared_ptr<rhi::AccelStruct>>;

class Sizer {
 public:
  Sizer(rhi::Device& gpu, const render::GpuScene& scene, unsigned iterations) : gpu_(gpu), scene_(scene), iterations_(iterations), stamps_(gpu.createTimestamps(2)) {}

  // GPU milliseconds of what `record` puts in one list.
  double timeList(const std::function<void(rhi::CommandList&)>& record) {
    rhi::CommandList* cl = gpu_.begin();
    cl->timestamp(stamps_.get(), 0);
    record(*cl);
    cl->timestamp(stamps_.get(), 1);
    cl->resolveTimestamps(stamps_.get(), 0, 2);
    gpu_.wait(gpu_.submit(cl));
    std::uint64_t t[2];
    gpu_.readTimestamps(*stamps_, 0, 2, t);
    return static_cast<double>(t[1] - t[0]) * 1000.0 / static_cast<double>(gpu_.caps().timestampFrequency);
  }

  // Makes one structure per set (with the compaction flag), builds them all in one list `iterations` times (the first is a warm-up), compacts them. `keep`
  // receives the uncompacted structures.
  Row measure(const std::string& name, const std::vector<GeometrySet>& sets, Blas* keep) {
    Row row;
    row.name = name;
    Blas blas;
    const auto created = std::chrono::steady_clock::now();
    for (const GeometrySet& set : sets) {
      blas.push_back(gpu_.createBlas({set.data(), static_cast<std::uint32_t>(set.size()), false, true}));
      row.geometries += set.size();
      for (const rhi::TriangleGeometry& g : set) row.triangles += g.indexCount / 3;
      row.prebuild += blas.back()->bytes();
      row.scratch += blas.back()->scratchBytes();
      row.committed += roundUp(blas.back()->bytes());
    }
    row.createMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - created).count();
    row.structures = blas.size();
    if (blas.empty()) return row;
    const auto buildAll = [&](rhi::CommandList& cl) {
      cl.use(scene_.vertices.get(), rhi::UseVertex | rhi::UseNonPixelRead);
      cl.use(scene_.indices.get(), rhi::UseIndex | rhi::UseNonPixelRead);
      for (const auto& b : blas) cl.buildAccel(b.get());
      for (const auto& b : blas) cl.accelBarrier(b.get());
    };
    std::vector<double> times;
    for (unsigned i = 0; i <= iterations_; ++i) {
      const double ms = timeList(buildAll);
      if (i > 0) times.push_back(ms);
    }
    row.buildMedianMs = medianOf(times);
    row.buildMinMs = *std::min_element(times.begin(), times.end());
    rhi::CommandList* cl = gpu_.begin();
    for (const auto& b : blas) cl->queryCompactedSize(b.get());
    gpu_.wait(gpu_.submit(cl));
    Blas compact;
    for (const auto& b : blas) {
      compact.push_back(gpu_.createCompactedBlas(*b));
      if (!compact.back()) throw rhi::Error(rhi::kLimitExceeded, "a structure reports no compacted size", __FILE__, __LINE__);
      row.compacted += b->compactedBytes();
      row.compactedCommitted += roundUp(b->compactedBytes());
    }
    row.compactMs = timeList([&](rhi::CommandList& list) {
      for (std::size_t i = 0; i < blas.size(); ++i) list.compactAccel(compact[i].get(), blas[i].get());
      for (const auto& c : compact) list.accelBarrier(c.get());
    });
    if (keep) *keep = std::move(blas);
    return row;
  }

 private:
  static std::uint64_t roundUp(std::uint64_t bytes) { return (std::max<std::uint64_t>(bytes, 256) + kAllocationGranule - 1) / kAllocationGranule * kAllocationGranule; }

  rhi::Device& gpu_;
  const render::GpuScene& scene_;
  unsigned iterations_;
  std::shared_ptr<rhi::TimestampSet> stamps_;
};

double mib(std::uint64_t bytes) { return static_cast<double>(bytes) / (1024.0 * 1024.0); }

void printRow(const Row& r) {
  std::printf("  %-44s %6zu %7zu %9llu %9.2f %9.2f %9.2f %9.2f %9.2f %9.3f %9.3f %9.3f %9.3f\n", r.name.c_str(), r.structures, r.geometries, static_cast<unsigned long long>(r.triangles), mib(r.prebuild), mib(r.committed), mib(r.compacted), mib(r.compactedCommitted), mib(r.scratch), r.buildMedianMs, r.buildMinMs, r.compactMs, r.createMs);
}

void printHeader() {
  std::printf("  %-44s %6s %7s %9s %9s %9s %9s %9s %9s %9s %9s %9s %9s\n", "configuration", "BLAS", "geoms", "triangles", "prebuild", "allocated", "compacted", "cmp alloc", "scratch", "build med", "build min", "compact", "cpu make");
  std::printf("  %-44s %6s %7s %9s %9s %9s %9s %9s %9s %9s %9s %9s %9s\n", "", "", "", "", "MiB", "MiB", "MiB", "MiB", "MiB", "gpu ms", "gpu ms", "gpu ms", "ms");
}

// The top-level structure of `count` instances over the car parts' structures (and the course's as instance 0): its size, and the GPU time of a full build and of a refit.
void measureTop(rhi::Device& gpu, Sizer& sizer, const Blas& parts, const std::shared_ptr<rhi::AccelStruct>& course, unsigned count, unsigned iterations) {
  rhi::BufferDesc bd;
  bd.bytes = sizeof(rhi::AccelInstance) * count;
  bd.mem = rhi::Memory::Upload;
  auto instances = gpu.createBuffer(bd);
  Blas refs = parts;
  if (course) refs.push_back(course);
  std::vector<rhi::AccelStruct*> raw;
  for (const auto& r : refs) raw.push_back(r.get());
  auto tlas = gpu.createTlas({instances.get(), count, true, raw.data(), static_cast<std::uint32_t>(raw.size())});
  const auto write = [&](unsigned frame) {
    auto* d = reinterpret_cast<rhi::AccelInstance*>(instances->mapped());
    std::memset(d, 0, bd.bytes);
    for (unsigned i = 0; i < count; ++i) {
      rhi::AccelInstance& in = d[i];
      in.transform[0] = in.transform[5] = in.transform[10] = 1.0f;
      in.transform[3] = static_cast<float>(i % 20) * 5.0f + static_cast<float>(frame) * 0.01f;
      in.transform[11] = static_cast<float>(i / 20) * 5.0f;
      in.idAndMask = i | (0xFFu << 24);
      in.blas = (i == 0 && course ? course : parts[i % parts.size()])->gpuAddress();
    }
  };
  std::vector<double> full, update;
  for (unsigned i = 0; i <= iterations; ++i) {
    write(i);
    const double ms = sizer.timeList([&](rhi::CommandList& cl) { cl.buildAccel(tlas.get()); cl.accelBarrier(tlas.get()); });
    if (i > 0) full.push_back(ms);
  }
  for (unsigned i = 0; i <= iterations; ++i) {
    write(i + 100);
    const double ms = sizer.timeList([&](rhi::CommandList& cl) { cl.buildAccel(tlas.get(), true); cl.accelBarrier(tlas.get()); });
    if (i > 0) update.push_back(ms);
  }
  std::printf("  TLAS of %u instances (%zu structures): %.3f MiB result, %.3f MiB scratch; full build median %.4f ms (min %.4f), refit median %.4f ms (min %.4f)\n", count, raw.size(), mib(tlas->bytes()), mib(tlas->scratchBytes()), medianOf(full), *std::min_element(full.begin(), full.end()), medianOf(update), *std::min_element(update.begin(), update.end()));
}

void printCensus(const char* what, const Census& c, std::size_t pieces) {
  std::printf("  %s: %zu draw ranges, %llu triangles:", what, pieces, static_cast<unsigned long long>(c.total()));
  for (std::size_t k = 0; k < kKinds; ++k) std::printf(" %s %llu", kKindNames[k], static_cast<unsigned long long>(c.triangles[k]));
  std::printf("\n");
}

int runSurvey(const Options& o) {
  auto game = load::DiscGame::open(o.disc);
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const std::size_t courses = game.value->release().geometry.courseEntries.size();
  std::printf("%zu courses\n%6s %7s %7s %9s %9s %9s %9s %9s %9s %7s\n", courses, "course", "blocks", "meshes", "opaque", "alphatest", "blended", "billboard", "glass", "all", "props");
  for (std::size_t c = 0; c < courses; ++c) {
    auto source = loadFrameSource(o.disc, c, o.threads);
    if (!source.ok()) {
      std::printf("%6zu %s\n", c, source.error.c_str());
      continue;
    }
    auto scene = render::prepareScene(source.value.assets);
    if (!scene.ok()) {
      std::printf("%6zu %s\n", c, scene.error.c_str());
      continue;
    }
    const std::vector<Piece> pieces = courseOf(scene.value);
    const Census census = censusOf(pieces);
    std::printf("%6zu %7zu %7zu %9llu %9llu %9llu %9llu %9llu %9llu %7zu\n", c, scene.value.courseBlocks.size(), scene.value.meshes.size(), static_cast<unsigned long long>(census.triangles[0]), static_cast<unsigned long long>(census.triangles[1]), static_cast<unsigned long long>(census.triangles[2]), static_cast<unsigned long long>(census.triangles[3]), static_cast<unsigned long long>(census.triangles[4]), static_cast<unsigned long long>(census.total()), scene.value.props.places.size());
    std::fflush(stdout);
  }
  return kExitOk;
}

}  // namespace

int runRtSize(std::span<const std::string_view> args) {
  Options o;
  if (!parseOptions(args, o)) {
    std::fprintf(stderr, "usage: kamatatool rt-size <disc> [--course N] [--adapter name] [--instances N] [--iterations N] [--threads N] [--debug] | <disc> --survey [--threads N]\n");
    return kExitError;
  }
  if (o.survey) return runSurvey(o);
  auto source = loadFrameSource(o.disc, o.course, o.threads);
  if (!source.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", source.error.c_str());
    return kExitError;
  }
  auto prepared = render::prepareScene(source.value.assets);
  if (!prepared.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", prepared.error.c_str());
    return kExitError;
  }
  const render::Scene& scene = prepared.value;
  try {
    rhi::DeviceOptions options;
    options.adapter = o.adapter;
    options.debug = o.debug;
    const auto gpu = rhi::Device::create(rhi::builtBackend(), options);
    if (!gpu->caps().rayQuery) {
      std::fprintf(stderr, "kamatatool: %s has no inline ray queries\n", gpu->adapterName().c_str());
      return kExitError;
    }
    const render::GpuScene gpuScene = render::uploadScene(*gpu, scene);
    const std::vector<Piece> course = courseOf(scene), props = propsOf(scene), car = carOf(scene, 0);
    std::printf("course %zu on %s (timestamp %.0f MHz, debug layer %s), %zu scene meshes, %zu blocks\n", o.course, gpu->adapterName().c_str(), static_cast<double>(gpu->caps().timestampFrequency) / 1e6, gpu->debugLayerActive() ? "on" : "off", scene.meshes.size(), scene.courseBlocks.size());
    printCensus("course blocks", censusOf(course), course.size());
    printCensus("props parts", censusOf(props), props.size());
    printCensus("car 0, level 0 bodies", censusOf(car), car.size());
    std::printf("  props: %zu places of %zu parts\n", scene.props.places.size(), scene.props.parts.size());

    Sizer sizer(*gpu, gpuScene, o.iterations);
    const auto all = [](const Piece&) { return 0u; };
    const auto byBlock = [](const Piece& p) { return p.block; };
    const auto byMesh = [](const Piece& p) { return p.mesh; };
    printHeader();
    Blas courseBlas, carBlas;
    printRow(sizer.measure("course, opaque, one BLAS", groupGeometry(scene, gpuScene, course, all), &courseBlas));
    printRow(sizer.measure("course, opaque, one BLAS per block", groupGeometry(scene, gpuScene, course, byBlock), nullptr));
    printRow(sizer.measure("course, opaque, one BLAS per mesh", groupGeometry(scene, gpuScene, course, byMesh), nullptr));
    printRow(sizer.measure("props, one BLAS per part", groupGeometry(scene, gpuScene, props, byBlock), nullptr));
    printRow(sizer.measure("car 0 level 0, one BLAS per part", groupGeometry(scene, gpuScene, car, byBlock), &carBlas));
    if (!carBlas.empty() && !courseBlas.empty()) measureTop(*gpu, sizer, carBlas, courseBlas[0], o.instances, o.iterations);
    gpu->flush();
    std::map<std::string, unsigned> messages;   // each distinct text once, with its count (the layer's 1328 comes once per buffer)
    for (const rhi::DebugMessage& m : gpu->takeDebugMessages()) ++messages[std::string(m.error ? "ERROR: " : "warning: ") + m.text];
    for (const auto& entry : messages) std::printf("  debug layer (x%u) %s\n", entry.second, entry.first.c_str());
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool
