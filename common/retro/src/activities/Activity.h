#pragma once

// One screen-owning object of a ported app: the main loop in runtime.cpp calls
// loop() after each input and render() when an update was asked for.
// GPL-3.0-or-later.
#include <Arduino.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Retro.h>

#include <memory>
#include <string>
#include <utility>

#include "../../lib/GfxRenderer/RevealedInteractions.h"
#include "../MappedInputManager.h"

// One thread runs everything here, so there is nothing to lock.
class RenderLock {
 public:
  enum class Mode { Blocking, Try };
  explicit RenderLock(Mode = Mode::Blocking) {}
  ~RenderLock() {}
  bool ownsLock() const { return true; }
  void unlock() {}
};

class Activity {
 protected:
  GfxRenderer& renderer;
  MappedInputManager& mappedInput;
  paintclock::SurfaceGate surfaceGate;

 public:
  Activity(const char*, GfxRenderer& r, MappedInputManager& m) : renderer(r), mappedInput(m) {}
  virtual ~Activity() = default;
  virtual void onEnter() {}
  virtual void onExit() {}
  virtual void prepareForSleep() {}
  virtual void loop() {}
  virtual void render(RenderLock&&) {}
  virtual void requestUpdate(bool = false) { retro::requestUpdate(); }
  virtual void requestUpdateAndWait() { retro::requestUpdate(); }
  virtual bool skipLoopDelay() { return false; }
  virtual bool preventAutoSleep() { return false; }
  virtual bool handleForcedRefresh() { return false; }
  virtual bool handleHomeGesture() { return false; }
  virtual uint32_t surfaceMeaning() const { return 0; }
  bool surfaceRevealed() const { return true; }
  void noteSurfaceBuilt() {}
  static void finish() { retro::leave(); }
};

// Each app says how to make its first activity: see RETRO_APP.
std::unique_ptr<Activity> retroCreate(GfxRenderer& renderer, MappedInputManager& input);
#define RETRO_APP(ActivityClass)                                                        \
  std::unique_ptr<Activity> retroCreate(GfxRenderer& r, MappedInputManager& m) {        \
    return std::unique_ptr<Activity>(new ActivityClass(r, m));                          \
  }
