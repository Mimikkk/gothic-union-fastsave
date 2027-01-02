#pragma once
#include "Common.h"

// PreviousSave.cpp, see there.
namespace GOTHIC_ENGINE {
void PreviousSave_FromManager(bool on);                 // CGameManager saves: SAVEINFO.SAV belongs to it
void PreviousSave_Protect(int slot);                    // before the engine empties the slot
void PreviousSave_Copied();                             // after it has copied the files of other worlds
void PreviousSave_Written(bool globals);                // after a save without a clone
bool PreviousSave_Take(int slot, std::string& folder);  // instead: whoever takes it settles the slot. false = it cannot be protected
void PreviousSave_Taken();                              // the engine has emptied the slot
void PreviousSave_ShowFailed(bool kept);
bool PreviousSave_Pending();
bool PreviousSave_GameDone();  // the frame after the save. true = the clone was told so just now
void PreviousSave_OnFrame();
void PreviousSave_Wait();
bool PreviousSave_EndClone();               // in the clone: settles the slot
bool PreviousSave_CloneDone(bool done);     // done: it ended with kDone. false = save again
void PreviousSave_TakeGameFiles(int slot);  // around saving again
void PreviousSave_PutGameFiles();
}
