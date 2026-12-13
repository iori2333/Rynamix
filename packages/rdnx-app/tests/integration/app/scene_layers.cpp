#include "app.h"
#include "dnx/platform.h"
#include <format>
#include <imgui.h>

int testMain() {
  using namespace dnx;
  platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;
  auto &render = app.state().render;
  ScenePresentation scene;
  const SceneBackground image{app.state().theme().file("startup.logo"), {}};
  auto frame = [&](const SceneBackground &background, float seconds) {
    render.beginFrame(Color::rgb(0, 0, 0));
    scene.background(render, background, 0, 1, 0, seconds);
    return render.device().readPixel(960, 540).b;
  };
  const auto full = frame(image, 0);
  expect(full > .5f, "direct entry displays the first cover immediately");
  const auto change = [&](const SceneBackground &next, float previous) {
    near(frame(next, 1), previous, .02,
         "preview loading before the change cannot advance a new cover");
    near(frame(next, 1), previous, .02,
         "first cover decode and upload cannot consume the fade");
  };
  change({}, full);
  near(frame({}, ui::Fade::selection / 2), full / 2, .02,
       "fade from cover to black");
  change(image, full / 2);
  near(frame(image, ui::Fade::selection / 2), full * .75, .02,
       "incoming image blends over snapshot");
  change({}, full * .75);
  near(frame({}, ui::Fade::selection / 2), full * .375, .02,
       "snapshot fades to black");
  near(frame({}, ui::Fade::selection / 2), 0, .02,
       "empty selection settles on black");
  scene.clear();
  app.runFor(.1);
  click(app, 665, 92);
  expect(!ImGui::GetCurrentContext(),
         "song menus run without a legacy context");
  click(app, 800, 70);
  const auto song = app.state().settings.librarySelection.songKey;
  click(app, 300, 488);
  expect(app.state().settings.librarySelection.songKey != song,
         "switching song details updates the live selection");
  click(app, 300, 92);
  SDL_Event text{};
  text.type = SDL_EVENT_TEXT_INPUT;
  text.text.windowID = SDL_GetWindowID(render.window());
  text.text.text = "song-03";
  SDL_PushEvent(&text);
  app.runFor(0);
  expect(app.state().settings.librarySelection.songKey.find("song-03") !=
             std::string::npos,
         "typing a query selects the matching fixture song");
  const auto slot = slotIndex(DecorationSlot::Character);
  auto &entries = app.state().library.decorations[slot];
  for (int i = 0; i < 7; ++i)
    entries.push_back({ResourceId(std::format("test/decoration-{}.json", i)),
                       image.cover,
                       std::format("Character {}", i),
                       {}});
  app.setStage(Stage::Decorations);
  app.runFor(.12);
  click(app, 1100, 190);
  click(app, 1030, 425);
  const auto &selected = app.state().settings.decorations.paths[slot];
  expect(selected == entries[5].descriptor.path(),
         "expanded second row selects the preview");
  click(app, 1100, 190);
  click(app, 1170, 425);
  expect(selected == entries[5].descriptor.path(),
         "collapsed rows stop receiving clicks");
  app.shutdown();
  return 0;
}
