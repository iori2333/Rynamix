#include "dnx/scene_transition.h"
#include "test.h"
int testMain(int, char **) {
  using dnx::SceneTransition;
  SceneTransition transition;
  transition.begin(169, 190);
  expect(!transition.update(SceneTransition::scene.fadeOut, false) &&
             transition.fadingOut(),
         "unprepared content cannot switch the scene");
  expect(!transition.update(10, false),
         "slow loading cannot bypass preparation");
  expect(transition.update(0, true),
         "ready content permits exactly one scene switch");
  transition.update(10);
  expect(transition.active(),
         "input stays gated until the new frame is prepared");
  transition.framePrepared();
  transition.update(0);
  transition.update(SceneTransition::scene.fadeIn + .01);
  expect(!transition.active(), "prepared incoming scene releases input");
  transition.begin(100, 200, SceneTransition::menu);
  const auto half = SceneTransition::menu.fadeOut / 2;
  expect(!transition.update(half, false) && transition.keepsBackground(),
         "menu transition keeps the current background");
  near(transition.opacity(), .5, 1e-6, "menu fades out at half duration");
  near(transition.shade(100), 150, 1e-6, "shade follows the outgoing fade");
  near(transition.backgroundBlend(), 1, 1e-6, "background does not fade");
  expect(transition.update(half, false), "menu does not wait for new audio");
  transition.framePrepared();
  transition.update(0);
  transition.update(SceneTransition::menu.fadeIn);
  expect(!transition.active(), "menu releases input after fade-in");
  return 0;
}
