#include <dnx/chart.h>
#include <dnx/scene_presentation.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  Library library;
  SongEntry song;
  song.resourceRoot = ResourceId("fixture/song");
  ChartMedia media;
  media.cover = "cover.png";
  auto source = [&](BackgroundDisplay mode) {
    return SceneBackground::forChart(library, song, media, mode);
  };

  const auto image = source(BackgroundDisplay::Image);
  expect(
      !image.cover.empty() && image.bga.path.empty() &&
          source(BackgroundDisplay::Bga).sameVisibleSource(image, false, false),
      "missing BGA retains the menu cover");
  media.bga = BgaReference{"clip.mp4", {}};
  const auto movie = source(BackgroundDisplay::Bga);
  const auto off = source(BackgroundDisplay::Off);
  expect(off.cover.empty() && off.bga.path.empty() &&
             !off.sameVisibleSource(image, false, false) &&
             off.sameVisibleSource({}, false, false),
         "disabled background is black");

  expect(movie.cover == image.cover && !movie.bga.path.empty() &&
             source(BackgroundDisplay::Image).bga.path.empty() &&
             !movie.sameVisibleSource(image, true, false) &&
             !image.sameVisibleSource(movie, false, true),
         "entering or leaving video fades even with the same cover");

  expect(movie.sameVisibleSource(image, false, false),
         "decoder failure keeps a matching cover");
  media.cover = "other.png";
  const auto other = source(BackgroundDisplay::Bga);
  expect(other.sameVisibleSource(movie, true, true) &&
             !other.sameVisibleSource(movie, false, false),
         "only the visible media determines identity");

  media.bga->loop = render::VideoLoop{1, 3};
  expect(!source(BackgroundDisplay::Bga).sameVisibleSource(movie, true, true),
         "different loop points change the BGA timeline");

  media.cover.clear();
  expect(source(BackgroundDisplay::Bga).sameVisibleSource(off, false, false),
         "no usable media falls back to black");
  return 0;
}
