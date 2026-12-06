#include "dnx/scene_transition.h"
#include "test.h"
int testMain(int, char **) {
  using dnx::SceneTransition;
  SceneTransition transition;
  transition.begin(169, 190);
  expect(!transition.update(SceneTransition::outDuration, false) &&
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
  transition.update(SceneTransition::inDuration + .01);
  expect(!transition.active(), "prepared incoming scene releases input");
  return 0;
}
