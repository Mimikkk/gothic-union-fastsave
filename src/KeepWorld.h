#pragma once
#include "Common.h"

// What KeepWorld.cpp and the rest of the plugin tell each other. Gothic I does not have this option.
namespace GOTHIC_ENGINE {
#if !ENGINE_G1
  bool OptInNextSession(int opt, Kind kind);   // what g_optOn will be in the next load or save

  void KeepWorld_OnFrame();
  void KeepWorld_Deleted(void* object);    // every object of the engine
  bool KeepWorld_Saves();                  // the save that runs is written there: no clone is needed
  bool KeepWorld_Writing();                // it returned, but its files are not complete yet
  void KeepWorld_Wait();
  void KeepWorld_EnterClone();
#else
  inline void KeepWorld_OnFrame() {}
  inline void KeepWorld_Deleted(void*) {}
  inline bool KeepWorld_Saves() { return false; }
  inline bool KeepWorld_Writing() { return false; }
  inline void KeepWorld_Wait() {}
  inline void KeepWorld_EnterClone() {}
#endif
}
