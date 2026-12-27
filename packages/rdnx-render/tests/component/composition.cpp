#include <array>

#include <dnx/render/composition.h>
#include <dnx/render/device.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx::render;
  auto device = Device::offscreen({160, 160}, {160, 160});
  expect(device != nullptr, "offscreen device");
  auto &canvas = device->canvas();
  auto white =
      device->upload({1, 1}, std::array<std::uint8_t, 4>{255, 255, 255, 255});
  auto blue =
      device->upload({1, 1}, std::array<std::uint8_t, 4>{0, 0, 255, 255});

  AnimationComposition comp;
  comp.duration = 1;
  comp.loop = false;
  const std::array<Point, 6> points{
      {{0, 0}, {40, 0}, {0, 40}, {0, 0}, {160, 0}, {0, 160}}};
  comp.meshes.push_back({points, 2, {{0, 0}, {1, 0}, {0, 1}}, {0, 1, 2}});

  auto &meshLayer = comp.layers.emplace_back();
  meshLayer.id = "mesh";
  meshLayer.type = AnimationComposition::Layer::Type::Mesh;
  meshLayer.texture = white.view();
  meshLayer.mesh = 0;
  meshLayer.frame = AnimationTrack(
      AnimationTrack::Curve{Interpolation::Linear, {{0, 0}, {1, 1}}});

  CompositionRenderer renderer;
  const auto draw = [&](double time, std::string_view channel = {}) {
    canvas.clear({0, 0, 0, 1});
    AnimationContext ctx;
    ctx.elapsed = time;
    ctx.channel = channel;
    renderer.draw(canvas, comp, ctx);
    return device->readPixel(36, 36);
  };
  expect(draw(0).r == 0 && draw(.5).r > .9f && draw(1).r == 0,
         "mesh interpolation and completion");
  comp.loop = true;
  expect(draw(1.5).r > .9f, "repeat mesh");

  // Group transform + Fill + Sprite + Sequence + Channel filtering.
  AnimationComposition::Layer group;
  group.id = "group";
  group.type = AnimationComposition::Layer::Type::Group;
  group.x = AnimationTrack::constant(20);
  group.y = AnimationTrack::constant(20);
  group.opacity = AnimationTrack::constant(1);

  AnimationComposition::Layer child;
  child.id = "top";
  child.channel = "overlay";
  child.type = AnimationComposition::Layer::Type::Sprite;
  child.texture = white.view();
  child.color = ColorTrack::constant({0, 1, 0, 1});
  child.size = {80, 80};
  child.pivot = {0, 0};
  group.children.push_back(child);
  comp.layers.push_back(group);

  const auto pixel = draw(.5);
  expect(pixel.g > .9f && pixel.r < .01f,
         "grouped sprite inherits offset and overlays mesh");
  const auto filtered = draw(.5, "overlay");
  expect(filtered.g > .9f && device->readPixel(10, 10).r < .01f,
         "channel filter isolates matching layers");

  // Sequence layer switches frames by fps.
  AnimationComposition seqComp;
  seqComp.duration = 1;
  seqComp.loop = true;
  auto &seq = seqComp.layers.emplace_back();
  seq.type = AnimationComposition::Layer::Type::Sequence;
  seq.frames = {white.view(), blue.view()};
  seq.fps = 2;
  seq.size = {160, 160};
  seq.pivot = {0, 0};
  canvas.clear({0, 0, 0, 1});
  AnimationContext seqCtx;
  seqCtx.elapsed = .2;
  renderer.draw(canvas, seqComp, seqCtx);
  expect(device->readPixel(80, 80).r > .9f, "sequence selects frame 0");
  canvas.clear({0, 0, 0, 1});
  seqCtx.elapsed = .6;
  renderer.draw(canvas, seqComp, seqCtx);
  expect(device->readPixel(80, 80).r < .01f &&
             device->readPixel(80, 80).b > .9f,
         "sequence advances to frame 1 by fps");

  // Prewarmed beat bursts and clip-clock pulses stay locked to exact beat
  // phase.
  AnimationComposition beatComp;
  beatComp.duration = 4;
  beatComp.loop = true;
  auto &beatLayer = beatComp.layers.emplace_back();
  beatLayer.type = AnimationComposition::Layer::Type::Particles;
  beatLayer.x = AnimationTrack::constant(80);
  beatLayer.y = AnimationTrack::constant(80);
  auto &em = beatLayer.particles.emplace();
  em.texture = white.view();
  em.onBeat = .5;
  em.burst = 1;
  em.prewarm = true;
  em.maxLife = .9f;
  em.life = AnimationTrack::constant(.9f);
  em.size = AnimationTrack::constant(40);
  em.alpha = AnimationTrack(AnimationTrack::Curve{
      Interpolation::Linear, {{0, 1}, {.08, 1}, {.12, 0}}});

  const auto beatPixel = [&](double elapsed) {
    canvas.clear({0, 0, 0, 1});
    AnimationContext c;
    c.elapsed = elapsed;
    renderer.draw(canvas, beatComp, c);
    return device->readPixel(80, 80).r;
  };
  expect(beatPixel(0.02) > .9f && beatPixel(0.30) < .01f &&
             beatPixel(0.52) > .9f,
         "prewarmed onBeat fires at exact beat boundaries without maxLife "
         "phase shift");

  // Batched draws preserve draw order across textures, fills, and blends.
  {
    AnimationComposition whiteSprite;
    whiteSprite.duration = 1;
    auto &ws = whiteSprite.layers.emplace_back();
    ws.type = AnimationComposition::Layer::Type::Sprite;
    ws.texture = white.view();
    ws.size = {80, 80};
    ws.pivot = {0, 0};

    AnimationComposition blueSprite;
    blueSprite.duration = 1;
    auto &bs = blueSprite.layers.emplace_back();
    bs.type = AnimationComposition::Layer::Type::Sprite;
    bs.texture = blue.view();
    bs.size = {40, 40};
    bs.pivot = {0, 0};

    AnimationComposition redFill;
    redFill.duration = 1;
    auto &rf = redFill.layers.emplace_back();
    rf.type = AnimationComposition::Layer::Type::Fill;
    rf.color = ColorTrack::constant({1, 0, 0, 1});
    rf.size = {20, 20};
    rf.pivot = {0, 0};

    canvas.clear({0, 0, 0, 1});
    {
      const auto scope = renderer.batch(canvas);
      renderer.draw(canvas, whiteSprite,
                    AnimationContext::at(.1).atOrigin({20, 20}));
      renderer.draw(canvas, blueSprite,
                    AnimationContext::at(.1).atOrigin({20, 20}));
      renderer.draw(canvas, redFill,
                    AnimationContext::at(.1).atOrigin({20, 20}));
    }
    const auto centerRed = device->readPixel(25, 25);
    const auto midBlue = device->readPixel(45, 45);
    const auto outerWhite = device->readPixel(80, 80);
    expect(centerRed.r > .9f && centerRed.b < .01f && midBlue.b > .9f &&
               midBlue.r < .01f && outerWhite.r > .9f && outerWhite.b > .9f,
           "batched composition renderer preserves Z-order across sprites and "
           "fills");
  }

  return 0;
}
