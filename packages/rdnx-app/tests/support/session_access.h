#pragma once
#include "dnx/game/session.h"

namespace dnx::game {
// Integration fixtures supply synthetic charts before entering gameplay and
// advance a silent clock without clearing the current judgment history.
struct SessionTestAccess {
  static PreparedChart &prepared(Session &s) { return s.prepared_; }
  static Chart &chart(Session &s) { return s.prepared_.chart; }
  static void setBars(Session &s, double bars) { s.nowBars_ = bars; }
};
} // namespace dnx::game

using dnx::game::SessionTestAccess;
