#include "render/menu_trail/menu_figure_pass.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "render/frontend/layer2d.h"
#include "rhi/error.h"

#include "g_figure_ps.h"
#include "g_figure_vs.h"

namespace kamata::render {
namespace {

struct Root {
  float scale, width, height, offsetX;
};
constexpr rhi::Layout kLayout = rhi::makeLayout("menu figure", /*graphics*/ true, {rhi::constantsParam(0, sizeof(Root) / 4), rhi::bufferParam(0)});

constexpr std::uint32_t kGameHeight = static_cast<std::uint32_t>(kLayer2dHeight);
// The picture's width on the game's scale for a layer `width` wide: whole, from 640 to the widest layer.
std::uint32_t widthOf(float width) { return static_cast<std::uint32_t>(std::clamp(std::round(width), kLayer2dWidth, kLayer2dMaxWidth)); }

}  // namespace

struct MenuFigurePass::Impl {
  rhi::Device* device = nullptr;
  std::shared_ptr<rhi::Pipeline> pipeline;
  std::vector<std::shared_ptr<rhi::Buffer>> buffers;
  std::uint32_t scale = 0, width = 0;   // the picture's scale and width on the game's scale
  std::shared_ptr<rhi::Texture> picture;
  std::shared_ptr<rhi::DescriptorSet> set;
  bool drawn = false;   // the picture holds a figure

  // The picture for `wanted` (made again when the scale or width changes; the earlier one may still be read by a frame in flight: the device keeps it until the GPU is past this point).
  void ensure(std::uint32_t wanted, std::uint32_t wantedWidth) {
    if (picture && scale == wanted && width == wantedWidth) return;
    if (picture) device->retire(picture);
    if (set) device->retire(set);
    rhi::TextureDesc d;
    d.fmt = rhi::Format::RGBA8Unorm;
    d.w = wantedWidth * wanted;
    d.h = kGameHeight * wanted;
    d.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
    d.name = "menu figure coverage";
    picture = device->createTexture(d);
    set = device->createDescriptorSet(1, "menu figure");
    set->set(0, picture.get());
    scale = wanted;
    width = wantedWidth;
    drawn = false;
  }
};

MenuFigurePass::MenuFigurePass(rhi::Device& device, std::uint32_t framesInFlight) : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  m.device = &device;
  if (framesInFlight == 0) rhi::fail(rhi::kLimitExceeded, "menu figure pass: no frame in flight", __FILE__, __LINE__);
  rhi::GraphicsDesc d;
  d.layout = &kLayout;
  d.vs = {"figure-vs", rhi::ShaderStage::Vertex, g_figure_vs, sizeof g_figure_vs};
  d.ps = {"figure-ps", rhi::ShaderStage::Pixel, g_figure_ps, sizeof g_figure_ps};
  d.depthFormat = rhi::Format::Unknown;
  d.raster.cull = rhi::CullMode::None;
  d.colorFormats[0] = rhi::Format::RGBA8Unorm;
  m.pipeline = device.graphicsPipeline(d);
  for (std::uint32_t f = 0; f < framesInFlight; ++f) {
    rhi::BufferDesc b;
    b.bytes = std::uint64_t{kMaxMenuFigureTriangles} * sizeof(std::array<float, 6>);
    b.mem = rhi::Memory::Upload;
    b.usage = rhi::UseShaderRead;
    b.stride = 2 * sizeof(float);
    b.name = "menu figure corners";
    m.buffers.push_back(device.createBuffer(b));
  }
}

MenuFigurePass::~MenuFigurePass() = default;

core::Outcome<std::uint32_t> MenuFigurePass::draw(rhi::CommandList& cl, const MenuFigureDraw& figure, std::uint32_t layerScale, std::uint32_t slot) {
  using Result = core::Outcome<std::uint32_t>;
  Impl& m = *impl_;
  if (figure.triangles.size() > kMaxMenuFigureTriangles) return Result::failure("menu figure pass: " + std::to_string(figure.triangles.size()) + " triangles are more than the " + std::to_string(kMaxMenuFigureTriangles) + " a figure takes");
  if (layerScale == 0) return Result::failure("menu figure pass: a zero scale");
  m.ensure(layerScale, widthOf(figure.width));
  rhi::Buffer& corners = *m.buffers[slot % m.buffers.size()];
  const std::size_t count = figure.triangles.size();
  if (count > 0) std::memcpy(corners.mapped(), figure.triangles.data(), count * sizeof(std::array<float, 6>));
  cl.use(&corners, rhi::UseShaderRead);
  cl.use(m.picture.get(), rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {m.picture.get(), rhi::PassDesc::Clear, {0.0f, 0.0f, 0.0f, 0.0f}};   // nothing covered
  cl.beginPass(pass);
  if (count > 0) {
    cl.bindLayout(kLayout);
    cl.setViewport({0.0f, 0.0f, static_cast<float>(m.picture->width()), static_cast<float>(m.picture->height())});
    cl.setScissor({0, 0, static_cast<std::int32_t>(m.picture->width()), static_cast<std::int32_t>(m.picture->height())});
    cl.setBuffer(0, &corners);
    const Root root{static_cast<float>(m.scale), static_cast<float>(m.picture->width()), static_cast<float>(m.picture->height()), figure.offsetX};
    cl.setPipeline(m.pipeline.get());
    cl.setConstants(0, &root, sizeof root / 4);
    cl.draw(static_cast<std::uint32_t>(3 * count), 0);
  }
  cl.endPass();
  cl.use(m.picture.get(), rhi::UseShaderRead);
  m.drawn = true;
  return Result::success(m.set->baseIndex());
}

std::optional<std::uint32_t> MenuFigurePass::bind(rhi::CommandList& cl, std::uint32_t layerScale, float layerWidth) {
  Impl& m = *impl_;
  if (!m.drawn || m.scale != layerScale || m.width != widthOf(layerWidth)) return std::nullopt;
  cl.use(m.picture.get(), rhi::UseShaderRead);
  return m.set->baseIndex();
}

}  // namespace kamata::render
