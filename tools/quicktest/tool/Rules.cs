using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>A difference that is no fault, and why. Section, class and field are regular expressions for the whole text.</summary>
  sealed class Rule
  {
    public string Section, Class, Field, Reason;
    public bool AsSaved;                              // only when the value is the one from the time of the save
    public bool Moving;                               // only for what the engine moves as well, between two loads or since the save
    public bool Always;                               // for every load and save, else only for those of the Quickload that keeps the world
    public Func<string, string, string, bool> Test;   // name of the object, value after the engine's work, value after ours
  }

  /// <summary>
  /// Most rules are for a Quickload that keeps the living world: there an effect plays on that a load of the engine starts again. A plugin that lets the
  /// engine build the world anew has to give the same as the engine, so only the rules called Every(...) hold for it: what two games without any
  /// plugin do not agree on either.
  /// Never excuse what a player can see or what a savegame holds. Every rule needs a reason that was measured or read in the code;
  /// the addresses are functions of Gothic2.exe that show it.
  /// </summary>
  static class Rules
  {
    const string Asleep = "oCNpc/asleep", Mob = "oCMob.*", UnderWater = "FF003232", Shelf = "npc:ITEM_HELPER_INST";

    public static readonly List<Rule> All = new List<Rule>
    {
      // ---- The state of the game (state.cpp).
      // Whoever is asleep gets all of this anew when it wakes up.
      R("vob", Asleep, @"model\..*|ai\..*|bbox3D|leaves|bodyState|rigidBody\..*|mag_book\.MAG_HEIGHT|interactItemTargetState", "pose, animations and size: oCNpc::Enable 0x745D40 starts them again when somebody wakes up"),
      Every("vob|obj", "oCNpc(/.*)?", "activeOverlays|overlay", "how a zombie of Archolos dies: ZOMBIE_RANDOMDEATHVISUAL draws one of two overlays or none with every load", (name, a, b) => DeathOf(a) != DeathOf(b) && NoDeath(a) == NoDeath(b)),
      Every("vob|obj", "oCNpc(/.*)?", "activeOverlays|overlay", "how well somebody fights: B_SETRNGATTRIBUTESTOLEVEL of Archolos draws it with every load, and its overlays stay beside those of the savegame", (name, a, b) => Skilled(a, b)),
      Every("vob", "oCNpc", @"rigidBody\.(v|PLinMom)", "slides off the sheep it stands against, one of two ways by chance: the engine loaded one savegame twice and gave both", (name, a, b) => Slides(name) && SameLength(a, b)),
      Every("vob", "oCNpc", "trafoObjToWorld|bbox3D", "as above, for the time that passed since the load", (name, a, b) => Slides(name) && Walked(name, a, b)),
      Every("vob", "oCNpc", @"rigidBody\.(v|PLinMom)|trafoObjToWorld|bbox3D", "a wolf of quicklab that appeared inside of another one: it is pushed out, and which way depends on who moves first", (name, a, b) => name.StartsWith("npc:WOLF@") && Pushed(a, b)),
      // Taken out of the world before the save, but what he dropped still names him. Reading him gives him a daily routine again, 0x7485C9, so the
      // engine brings him back to where the dead are. Ours leaves him as he was, and writes him as the engine did.
      Saved("vob|waybox", "oCNpc/asleep|", "MISSING", "the owner of a dropped weapon who was not in the world any more", (name, a, b) => name.StartsWith("npc:") && b == "-"),
      Saved("rtn", ".*", "MISSING", "as above, his day", (name, a, b) => a.Contains("wpname=TOT") && b == "-"),
      Saved("vob", "oCItem", @"ai\.(owner|ignoreVobList)", "as above, what he dropped", (name, a, b) => a.Contains("@npc:") && b.EndsWith("set")),
      Saved("obj", "oCNpc/asleep", "flags|ai", "as above, in the savegame", (name, a, b) => b == "-" ? a == "oCAIHuman" : a.Length == 6 && a.Remove(2, 1) == b.Remove(2, 1)),
      Saved("vob", "oCNpc", @"ai\.cdStatOriginal", "whether it bumps into walls after its next jump. Who was saved in a jump loses that with a load of the engine: SetVob 0x50CAD0 notes it before the jump ends", (name, a, b) => a == "-" && b == "1"),
      R("vob", Asleep, @"percActive.*|canTalk|state\.curState\.stateTime", "seconds that run while somebody is awake"),
      Saved("vob", Asleep, @"blood\w*|divectr|divetime|swimtime|fallDown\w*|fightRange\w*|selfDist|speedTurn", "the values of its kind, still there from when it was awake. It wakes up without human_ai, so 0x745E43 sets each of them anew: 0x72F5B0, 0x6A5110"),
      R("vob", Asleep, @"inventory2\.selectedItem", "the cursor of an inventory that nobody sees"),
      Saved("vob", Asleep, @"head_visualName|model\.nodes", "an invisible helper without a head, as when it was saved", (name, a, b) => name.Contains("HELPER")),
      Saved("vob", Asleep, @"invSlot\[\]\..*|route\..*|globalVobTreeNode|em.*", "as when it was saved, and the next Quicksave writes the same"),
      R("vob", "oCMOB", "bbox3D|trafoObjToWorld|leaves", "the place of what somebody asleep holds; set when it wakes up", (name, a, b) => name.Contains("/slot:") || name.StartsWith("nobody/")),
      Moves("vob|obj", "oCNpc", "trafoObjToWorld|bbox3D|pos|rot|bbox", "runs on for one step while the game loads, as far as the time that passed", Walked),
      Every("vob", "zCVob", "trafoObjToWorld", "the engine turns what hangs on a fire once more with every savegame and rounds: it grows by one part in 2000", (name, a, b) => name.Contains(".pfx") && Near(a, b, Math.Max(.01, .002 * Largest(a)))),
      Every("list", "", "members", "the same ones, some steps away: a name here holds the place", (name, a, b) => Listed(a).Count() == Listed(b).Count() && Listed(a).All(x => Listed(b).Any(y => SameOne(name, x, y)))),
      Every("game", "spawns", "camPos", "where the game last looked who is near; found out again before the next look: oCSpawnManager::CheckInsertNpcs 0x777BE0"),
      Every("game", "spawns", "insertTime", "when it last looked: a clock that begins again after a second, and a game alone had 56 to 907", (name, a, b) => Near(a == "-" ? "0" : a, b == "-" ? "0" : b, 1000)),
      Every("game", "manager", "playTime", "the clock of the time played, in seconds", (name, a, b) => Near(a == "-" ? "0" : a, b == "-" ? "0" : b, 120)),
      Every("vob", "oCNpc(/asleep)?", @"(pos|vec)Flee|soundPosition|(hp|mana)Heal|fadeAwayTime|respawnTime|lastAction|inventory2\.(pos[xy]|maxSlots|viewArrow.*)|rbt\.isObstVobSmall|playerGroup|m_bAniMessageRunning|ai\.(createFlyDamage|angle_.*|hitpos|stopTurnVob|stopTurnVobSign|dummyLastVar)",
        "no constructor sets it, so it holds whatever was in memory, also after a load of the engine"),
      Every("vob", ".*", "lightColor(Dyn|Stat)(Dirty)?|lightDirectionStat", "the light it was last drawn with; worked out again when it is drawn"),
      Every("wp", "", "pos", "every load puts the points on the ground again, and that rounds", (name, a, b) => Near(a, b, .01)),
      Every("vob", ".*", "bsphere3D", "worked out from the box when it is first drawn", (name, a, b) => a == "-" || b == "-"),
      // Counters and notes of the engine that go on.
      Saved("vob", Asleep, @"csAllowedAsRole|state\.curState\.(index|loop|end)", "of somebody whom a script put into the world since the last load, as before the save"),
      Saved("vob", Asleep, "m_poCollisionObject", "left from when it was awake, and used again: zCVob::CreateCollisionObject 0x61E660"),
      Saved("vob", Asleep, @"state\.rtnRoute\..*", "the way that somebody asleep still has to go; a load of the engine looks for it again"),
      R("vob", Asleep, "groundShadowSizePacked", "the shadow of the last picture that somebody was in"),
      R("vob", ".*", "groundShadowSizePacked", "worked out when its shadow is first drawn, and then remembered: 0x600EB2", (name, a, b) => a == "-" || b == "-"),
      Saved("vob", "oCItem|oCMob.*|oCMOB|zCVob|zCVobAnimate|zCMover", "bIsInWater", "measured when it last moved by itself, 0x61E5B1. Something that hangs on a moved object is measured again only by a load. Only for small things that fade away: 0x601401"),
      Saved("vob", Asleep, "fight_waitTime|fight_waitForAniEnd", "a pause between two blows, looked at and ended in the next fight: 0x67E3E9, 0x67FF15"),
      Saved("vob", Asleep, "head_TexVarNr", "an invisible helper without a head, as when it was saved", (name, a, b) => name.Contains("HELPER")),
      Saved("vob", Asleep, "body_TexVarNr|head_TexVarNr|head_visualName", "NONE_16042_SQ301_GUARD and others choose their face by variables of the scripts. The engine sets those to 0 when a load begins (0x6C5EF3) and reads them after the people; ours keeps the face from before the save", (name, a, b) => Chosen.IsMatch(name)),
      R("vob", Asleep, "globalVobTreeNode", "left behind by the engine when somebody with an effect falls asleep; everybody looks at homeWorld first"),
      R("list", "", "members", "things in a chest or a bag: the engine puts them into the lists when it reads them, a script that makes them does not", (name, a, b) => (name == "vobs" || name == "items") && Listed(a).Concat(Listed(b)).All(n => n.Contains("/"))),
      Saved("vob", "oCNpc(/asleep)?", @"name\[\]|voice|senses|senses_range|visualAlpha(Enabled)?", "a savegame has no place for it: a load of the engine forgets what a script set, ours keeps it of somebody whom a script put into the world since the last load", (name, a, b) => !(a + b).Contains("QUICKTEST")),
      Saved("vob", "zCVobLight", "leaves", "the parts of the world that it reached before a script made it smaller", (name, a, b) => b.StartsWith("n=") || !a.Split(';').Except(b.Split(';')).Any()),
      Saved("vob", "oCTriggerScript|oCItem|oCMobInter|oCMobContainer|zCVob|zCVobLight|zCMover", "groundPoly|leaves", "the ground below something that a script made or moved, and the parts of the map around it; found when it is moved again or read from a file"),
      Every("vob", ".*Trigger.*", "nextOnTimer", "when it goes off, on the clock of the game: that begins with the end of the load", (name, a, b) => Near(a, b, 2000)),
      R("vob", ".*Trigger.*", "nextTimeTriggerable", "a moment that has passed: of one still to come zCTrigger::Archive 0x6109D4 writes how far away it is", (name, a, b) => a == "-"),
      Every("cutscene", "", "lastPlayResult", "set when it ends, before that whatever was in memory: loads of the engine show -1, 0 and others as well"),
      R("game", "", "MISSING|EXTRA", "fires.cpp goes straight to where the engine is two frames later, mode 2 compares that", (name, a, b) => name == "object routine now"),
      R("game", "game", "currentObjectRoutine|oldRoutineDay", "two frames ahead of the engine, as above"),
      Every("game", "game", "oldRoutineDay", "whether the lamps were looked at once already, which happens some frames after a load", (name, a, b) => a == "-1" || b == "-1"),
      Every("vob", "oCVisualFX", "fxStartTime", "the moment of this load"),
      Every("vob", "oCVisualFX", "dScriptEnd|collisionTime|oldFov[XY]", "whatever was in the memory: oCVisualFX::oCVisualFX 0x489AA0 does not set them and nothing reads them"),
      Every("vob", "oCNpc", @"model\.ani\[\]\.blendInOverride", "how an animation blends in that has just begun, by chance"),
      R("vob", "oCNpc(/asleep)?", @"model\.m_listOfVoiceHandles", "a cry from before the load; the engine takes it out once it is over: 0x57CC01"),
      R("vob", "zCVobSound.*", "soundRandTimer|activeSection", "written again while the sound plays"),
      R("vob", Mob, "npcsMax|npcsNeeded|optimalPosList|startPos|addName", "read from the model when somebody first uses it: oCMobInter::ScanIdealPositions 0x71DC30"),
      R("vob", Mob, @"model\..*|timerEnd|npcStateAni|mobStateAni", "notes of the last use, the next one begins with its own"),
      R("vob", "oCNpc", @"state\.rtnRoute\..*", "read only for those who are asleep: oCRtnManager::GetRoutinePos 0x7757D0"),
      Every("vob", "oCNpc.*", @"mag_book\.spells\[\]\.spellInfo|inventory2\.viewItem.*", "a note of the picture on the screen"),
      R("sym", "", "v", "the address of a list that PermMem makes anew with every load", (name, a, b) => name == "_PM_FOREACHTABLE" && a != "-" && b != "-"),
      Every("variable", "", @"v\[\]", "what the last call of a script into the game returned: CALL_RetValAs... reads it right after the next call. Frames run scripts, and our bar draws fewer", (name, a, b) => name == "CALLINT_RESULT"),
      Every("sym", "", @"v\[\]|MISSING|EXTRA", "the music that the scripts have seen last: no load touches it, and they look again in the next frame", (name, a, b) => name == "CURRENTMUSICZONE" || name == "SIGHTSCALING_CURRENTMUSICTHEMENAME"),
      Every("sym", "", "v", "how many events the scripts of Archolos looked through last: a constant, so no savegame holds it, and ..._EXECUTESLICES compares it with the list first and starts again", (name, a, b) => name == "RANDOMEVENTSMANAGER_LASTFUNCTIONSCOUNT" || name == "QUESTSEVENTSMANAGER_LASTFUNCTIONSCOUNT"),
      Every("sym", "", "v|MISSING|EXTRA", "the last line of the crafting menu: a constant that no savegame has and no load touches, set when the menu opens (CRAFTINGVIEW_RESET)", (name, a, b) => name == "CRAFTINGVIEWLASTCHOICE"),
      Every("sym", "", "v", "the buffer of LeGo for the files of scripts: no savegame has it, and the first save that needs more makes it larger", (name, a, b) => name == "_BIN_CCNT" || name == "_BIN_CLEN"),
      // Archolos keeps one of each thing on somebody outside of the map, only to look at. The files of a savegame show what is there.
      R("vob", Asleep, @"inventory2\.(inventory|packString)", "an archive packs the bag of somebody asleep into a text: oCNpcInventory 0x710040", (name, a, b) => name == Shelf),
      R("vob", "oCItem", "MISSING", "a thing that is in that text now, as above", (name, a, b) => name.StartsWith(Shelf + "/ITGR_")),
      Every("sym|variable", "", @"v(\[\])?", "the clocks of LeGo, in milliseconds", (name, a, b) => (name == "_TIMER" || name == "_TIMERGT") && Near(a, b, 5000)),
      R("sym", "", @"v\[\]|MISSING|EXTRA", "the last place that a script of Archolos chose for somebody to appear: a text, so no savegame holds it, and the engine keeps it as well", (name, a, b) => name == "SPAWNHORST_LASTWP"),
      R("sym", "", @"v(\[\])?", "addresses from the game that wrote the savegame: the same number, but the dump writes a name when something lies there now",
        (name, a, b) => (name == "TRIA_NPCPTR" || name == "TRIA_LAST") && a.StartsWith("@") != b.StartsWith("@")),
      Every("sym|variable", "", @"v(\[\])?", "an address in the memory of this game, and another process has it elsewhere: LeGo and Archolos look for it again after every load", (name, a, b) => Regex.IsMatch(name, "^(CURRPARSERSTACKADDRESS|FOREACHHNDL_PTR|_FF_SYMBOL)$") && a != "-" && b != "-"),
      Every("vob", "oCNpc.*", @"model\.protos", "the overlays: every load of the engine turns their order round", (name, a, b) => Reordered(a, b)),
      Every("sym", "", "v", "KmLib.dll and functions of it: Windows puts a library to another place, by steps of 64 KB, in each game", (name, a, b) =>
        Regex.IsMatch(name, @"^_KMLIB(HNDL|_\w+_PTR)$") && long.TryParse(a, out long x) && long.TryParse(b, out long y) && x > 0 && y > 0 && (x - y) % 0x10000 == 0),
      Every("sym", "", ".*", "a local variable of a script function, written before it is read and never saved", (name, a, b) => name.Contains(".")),
      Every("sky", "", "resultFogColor", "moves slowly from the color before the load to the one after it, with the engine as well", (name, a, b) => new[] { 16, 8, 0 }.All(at => Math.Abs((Convert.ToInt64(a, 16) >> at & 255) - (Convert.ToInt64(b, 16) >> at & 255)) <= 3)),
      // zCSkyControler_Outdoor::Unarchive 0x5EB730 reads the clock and the rain, nothing of these. RenderSkyPre 0x5EA850 works them out again in
      // the first picture, because the clock is another one. The clock itself is compared without any rule.
      Every("sky", "", @"masterState\.(polyColor|fogColor|domeColor[01]|fogDist)", "of the last picture before the load, with the engine as well"),
      R("game", "world", "renderingFirstTime", "a note of the last load: it makes room for textures in the first frame, 0x6217CB"),
      Every("game", "world", "unarchiveFileLen|unarchiveStartPosVobtree", "numbers for the bar of the loading screen: zCWorld::Unarchive 0x6269D0 sets them when there is one, and a sign in the corner has none"),
      Every("obj", "oCNpc", "rot", "turns on in the one frame between a load and the save after it, and that frame is not always as long", (name, a, b) => Near(a, b, .002)),
      Every("obj", "oCNpc", "bbox", "as above, in cm", (name, a, b) => a.Count(c => c == ',') == 5 && Near(a, b, 1)),
      Every("game", "world", "activeVobList|zoneGlobalList|zoneActiveList|zoneLastClassList", "a sum over the lists that are compared one by one"),
      Every("list", "", "members|order", "zCWorld::ProcessZones 0x6207F0 looks for them again in the first frame", (name, a, b) => name == "zones active"),
      Every("vob", "oCVisualFX|zCVob|zCPFXControler", "bbox3D|leaves|groundPoly", "the cloud of particles is as large as it was once, or as a point: two games without the plugin loaded one savegame and gave both", (name, a, b) => name.Contains(".pfx")),
      // Effects play on instead of starting again.
      R("vob", "oCVisualFX", "age|levelTime|m_fSleepTimer|sleepingMode|trjUpdateTime|leaves|groundPoly|bbox3D|trafoObjToWorld", "an effect that plays on, a load of the engine starts it again"),
      R("vob", "zCVob|zCPFXControler|zCMover", "bbox3D|leaves", "the cloud of particles is as large as the savegame says, a load of the engine starts it again", (name, a, b) => name.Contains(".pfx")),
      R("vob", "zCVob|zCPFXControler", "groundPoly", "the ground below the middle of such a cloud. Only light, shadows and models ask for it: 0x6003C2, 0x60068C, 0x600D0A, 0x60482E", (name, a, b) => name.Contains(".pfx") && a != "-" && b != "-"),
      R("vob", "zCVobLight", "groundPoly", "as above: a light of a flame moved in the game to where the older savegame has it, so it stays, and 0x61ACD0 keeps the old ground while that is anywhere below. No light is asked for it", (name, a, b) => a != "-" && b != "-"),
      R("vob", "zCVob", "trafoObjToWorld", "a thing that scripts have put nowhere: a place that is no number stays none", (name, a, b) => a.StartsWith("nan,") && b.StartsWith("nan,")),
      // Of oCGame, and no load touches them: TriggerChangeLevel 0x6C7AF0, SetupPlayers 0x6C44CA and EnvironmentInit 0x6C4B03 write them.
      Every("game", "game", "loadNextLevel(Name|Start)|startpos|pl_light", "of the last change of the map in this session, with the engine as well"),
      R("sky", "", "m_bLevelChanged", "a sky is new after a change of the map, until its textures are first used: 0x5E742B"),
      Saved("way", "", "door", "two doors stand in one place, and the engine takes whichever comes first", OnePlace),
      R("vob", "zCVob|zCVobAnimate|oCMob.*", "refs", "one for the door that a way has, see above. Two or more is a leak", (name, a, b) => Near(a, b, 1)),
      Every("vob", "oCNpc/dead", "refs", "one for the sound of the body that falls, as long as it plays: 0x4F161D", (name, a, b) => Near(a, b, 1)),
      Saved("vob", "zCVobLight", "bbox3D", "one step of rounding in the last digit"),
      Saved("vob", "zCVobLight", "trafo", "a copy of its place that the engine makes when somebody asks for it: zCVob::CreateTrafoLocal 0x61D100", (name, a, b) => a == "-" && b == "set"),
      R("vob", "zCCSCamera", "(cam|target)KeysRefVob|initialPose(Cam|Target)RefVob|actTargetFocus|refs", "who was in the last talk. zCAICamera::StartDialogCam names both anew for every shot: 0x4B3877 and 0x4B38B5", (name, a, b) => name.Contains("DIALOGCAM_")),
      Saved("vob", "zCCSCamera", "keysPreProcessed|initialized", "a camera of talks that has been used before, as in the second talk of any game: 0x4C5540 sets one of them, 0x4C41D0 the other", (name, a, b) => name.Contains("DIALOGCAM_") && a == "-" && b == "1"),
      R("list", "", "members|order", "effects far away sleep already; the others are sent to sleep after a load of the engine", (name, a, b) => name == "active"),
      Every("check", "", "entries", "sums of what is compared one by one"),
      // As when it was saved, and a load of the engine changes it.
      R("vob", "oCItem", @"change_(atr|value)\[\]", "how much food and potions heal: scripts (C_ITEM.magic) work that out again for everybody who looks at them, and using them does not read it", (name, a, b) => Regex.IsMatch(name, "(^item:|/)IT(PO|FO|PL|AT)_")),
      Saved("vob", "oCItem", @"change_atr\[\]|change_value\[\]|count\[\]|text\[\]|description", "a load of the engine runs the script of every item again, with the script variables of that moment"),
      // In the file they are ACTIVE, because the bow is worn. A load of the engine takes that off, and then every savegame packs them into the text of
      // the bag, 0x710040, also the engine's own. A load makes a new thing out of that, as of everything else in the bag.
      R("vob", "oCItem", @"trafoObjToWorld|bbox3D|collDetection(Static|Dynamic)|showVisual", "arrows in a bag, which nobody sees: the first load of a savegame takes them from the file, the next one makes them from the text of the bag",
        (name, a, b) => Regex.IsMatch(name, @"^npc:[^/]+/ITRW_\w*(ARROW|BOLT)$") && (b == "-" || b == "1" && a == "-" || b == "1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1")),
      Every("vob", "oCItem", @"ai\.trailTime", "of an arrow that lies there: the constructor 0x6A0120 does not set it, so it holds whatever was in memory, and only the trail of a flying one uses it"),
      Saved("vob", "oCItem", "flags|refs|visual|showVisual", "worn or kept as when it was saved", (name, a, b) => name.StartsWith("npc:") || name.StartsWith("oCMobContainer:")),
      // The next savegame shows whether it is as the last one says: the first rule is only for what a savegame holds.
      Saved("obj", "zCMover", "actKeyframe|nextKeyframe|advanceDir|actKeyPosDelta|moveSpeedUnit", "swims on in the same direction. A load of the engine turns it round: PART4_STARTMOVERS is a zCTriggerWorldStart that fires with every load, 0x61A4E0, 0x612CB0", (name, a, b) => name.Contains("FLOATIE")),
      R("vob", "zCMover", "actKeyframe|nextKeyframe|advanceDir|actKeyPosDelta|moveSpeedUnit", "swims on in the same direction, as above", (name, a, b) => name.Contains("FLOATIE")),
      Saved("obj", "zCMover", "bbox", "a cloud of particles, as when it was saved", (name, a, b) => name.Contains(".pfx")),
      Saved("obj", "zCVobAnimate", "rest0", "its box: a load of the engine turns and rounds it once more", SameButBox),
      R("vob", "zCVob|zCMover|oCMO.*|oCMob.*", @"rigidBody\..*", "what is left of a fall that is over: zCVob::SetPhysicsEnabled 0x61D190 stops it before the next one"),
      R("vob", "oCMOB|oCItem", "visual|MISSING", "quivers and weapons of nobody: a load of the engine leaves some behind in the list of objects, a fast one clears them away", (name, a, b) => name.StartsWith("nobody/")),
      R("vob", "zCVobLight", "showVisual", "a light has no visual that could be shown"),
      Every("game", "world", "vobFarClipZ", "worked out in every frame from the zones around the hero: zCZoneVobFarPlane::ProcessZoneList 0x63CFA0"),
      R("vob", "zCVobLight", "trafoObjToWorld", "the light of an effect is turned: it shines the same in every direction", SamePlace),
      R("vob", "zCVobSoundDaytime", "sfx2?", "loaded when its hour first comes, and kept from then on"),
      Every("game", "talk", ".*", "whoever talked before the load. The engine keeps that as well, and the next talk sets it"),
      Every("game", "game", "showPlayerStatus", "the bars are hidden in a talk, also when it was before the load, as above"),
      Every("sky", "", "resultFog(Scale|Near|Far|SkyNear|SkyFar)", "moves slowly from the place before the load to the one after it, with the engine as well"),
      Every("sky", "", "userFogFar|m_overrideColor|m_fSkyScale", "the fog of the place where the camera was in the last picture: zCZoneZFog::ProcessZoneList 0x63C7A0 sets it anew for every picture"),
      R("vob", Asleep, "effectList|refs", "the engine puts the fire of a beast out when it falls asleep (0x73E170) and lights it when it wakes up (0x746348), a load of the engine lights it before that (0x748689)", (name, a, b) => name.StartsWith("npc:SHADOWBEAST_ADDON_FIRE") && (b == "-" || a == "7" && b == "3")),
      R("vob", "oCVisualFX|zCVobLight", "MISSING", "the fire of such a beast, as above; awake without it is a FAIL, as its effectList is empty then", (name, a, b) => (name + a).Contains("SPELLFX_FIREARMOR")),
      R("game", "object routine now", "MISSING|EXTRA", "a fire that our way lights or puts out at once, and the engine two frames later"),
      Every("sky", "", @"underwaterStartTime|oldFov[XY]|masterState\.time|m_overrideColor|resultFogColorOverride|m_bWindVec", "whatever was in memory until the sky needs it: three games without the plugin gave three values. The flags that say whether they count are compared"),
      Every("sky", "", @"m_bSunVisible|rainFX\.camLocationHint|scrPoly(Alpha|Color)", "found out again for every picture: the last two are the glare of the sun, 0x5E784E"),
      Every("sky", "", "resultFogColor(Override)?", "the color of the water, as below", (name, a, b) => a == UnderWater || b == UnderWater),
      Every("sky", "", "underwaterFX", "whether the camera was below the water in the last picture before the load: zCSkyControler_Mid::SetUnderwaterFX 0x5DFFE0"),
      Every("sky", "", @"m_bColorChanged|masterState\.(poly|fog|dome)Color\d?", "the same small steps: one of them is about 2 of 255", (name, a, b) => a == "-" || b == "-" || Near(a, b, 5)),
      Every("sky", "", "skyPFXTimer", "how long until the next shooting star, a random number: zCSkyControler_Outdoor::RenderSkyPFX 0x5E9F55"),
      Every("sky", "", "m_bOverrideColorFlag", "whether the camera was in coloured fog in the last picture before the load: the sky stays, and zCWorld::ProcessZones 0x620840 finds it out for every picture"),
      Every("sky", "", @"relightCtr|m_bWindVec", "how many pictures the sky has seen, and the wind, which is chance"),
      Every("sky", "", @"lastRelightTime|masterTimeLast|masterState\.fogDist", "the sky follows the clock in small steps", (name, a, b) => Near(a, b, .01)),
      Every("game", "world", "masterFrameCtr", "how many pictures the world has seen"),
      Every("lost", "", "MISSING|n", "somebody or something that the game alone left in memory, now or in a scenario before, and the plugin did not", (name, a, b) => b == "-" || double.Parse(b) < double.Parse(a)),
      Every("lost", "", "n", "a new game leaves the hero of the one before in memory, without the plugin as well, and this side has begun one more", (name, a, b) => name == "npc:PC_HERO" && a != "-" && b != "-" && double.Parse(b) == double.Parse(a) + 1),
      R("vob", "oCVisualFX|zCVob", "EXTRA", "an effect or a flame that has ended and fades away", (name, a, b) => b.StartsWith("state=fading")),
      // A new model starts with 1, zCModel::Init 0x578137. Only zCModel::AdvanceAnis 0x57CC95 reads it, to smooth a running animation.
      Every("vob", "zCVob", @"model\.isVisible", "whether it was inside the view of the last picture that looked at it: zCVob::Render 0x601940 finds that out anew each time", (name, a, b) => a == "1" && b == "-"),
      R("vob|obj", "zCPFXControler", "(pfxS|s)tartOn", "every load of a savegame clears it: zCPFXControler::Unarchive 0x614A65", (name, a, b) => b == "1"),
      Every("vob", "zCVobSound.*", "sfxHandle", "the number of the sound that plays right now"),
      R("vob", "zCVobSound.*", "soundIsRunning", "a sound that plays on, a load of the engine starts it again", (name, a, b) => a == "-"),
      R("vob", "zCVobSound.*", "soundAutoStart", "it plays already, so nothing has to start it", (name, a, b) => a == "1" && b == "-"),
      R("vob", "zCVobSound.*", "obstruction(FrameTime|0|1)", "a sound that plays on looks every second whether a wall is in the way: zCVobSound::CalcObstruction 0x63DC80. The engine starts it again with -1"),
      Every("obj", "zCTrigger.*", @"rest\d", "how long until it may be triggered again, 0x6109D4: some pictures more or less passed between the load and the save", (name, a, b) => SameButWait(a, b)),
      Saved("obj", "zCVobSound.*", "rest0|soundIsRunning", "a sound that plays on, a load of the engine starts it again"),
      Every("obj", "zCVobSound.*", "soundIsRunning", "a sound that comes now and then, like an owl, began between the load and the save", (name, a, b) => a == "0"),
      R("game", "game", "m_fEnterWorldTimer", "the picture comes back at once. After a load of the engine the game's own renderer stays black for 2.5 s", (name, a, b) => b == "2500"),
      Every("vob|game", "zCVob|camera", @"(ai\.)?camSysFirstPos", "where the camera began to look for a free place: two games without the plugin were 23 cm apart", (name, a, b) => Near(a, b, 100)),
      Every("vob|game", "zCVob|camera", @"(ai\.)?raysCasted", "how many looks the camera needed for the last picture"),
      Every("game", "world", "traceRayVobList", "what the last question for a line of sight met"),
      Every("note|skipped", "", ".*", "about the dump itself"),
      Every("waybox", "", "found|bbox", "a first guess who is near; oCSpawnManager::CheckInsertNpc 0x7780B0 then works out the exact place"),
      Every("list", "", "order", "every load of the engine turns the order round, so nothing counts on it"),
      Every("living|lost", "", "n|EXTRA|MISSING", "models and textures that stay loaded; what grows from load to load is a check of its own", (name, a, b) => name != "npc:PC_HERO"),

      // ---- The files of a savegame (Savegame.cs).
      Every("file", "", "text", "the time of the save", (name, a, b) => Same(a, b, @"^(date |SaveDate=|user ).*$")),
      Every("file", "", "text", "the name that a Quicksave gets", (name, a, b) => Same(a, b, @"^Title=.*$")),
      Every("file", "", "text", "a clock that a script reads when it begins again", (name, a, b) => Same(a, b, @"^\.?(NEXT|DELAY|GAMETIME)=.*$")),
      Every("file", "", "text", "Archolos names its own Quicksave and counts the days from 1; the engine's savegame next to it was made without that", (name, a, b) => name.StartsWith("SAVEINFO") && Same(a, b, @"^\s*(Title|WorldName|TimeDay)=.*$")),
      Every("file", "", "text", "seconds that pass while the savegames are written", (name, a, b) => Same(a, b, @"^\s*PlayTimeSeconds=.*$") && Near(a.Split(':').Last(), b.Split(':').Last(), 15)),
      R("obj", Asleep, @"slot\[\]\.vob\.flags", "whether the weapon is drawn: oCNpc::Enable 0x745D40 takes it out of its slot and puts it on again when somebody wakes up", (name, a, b) => (Convert.ToInt32(a, 16) ^ Convert.ToInt32(b, 16)) == 1),
      R("obj", "oCNpc/asleep", @"ai\.(floorY|waterY|ceilY|feetY|headY|fallDistY|fallStartY)", "of somebody who fell asleep between load and save, measured again at waking up: oCNpc::Enable 0x745D40"),
      Every("obj", "oCNpc", @"ai\.(floorY|waterY|ceilY|feetY|headY|fallDistY|fallStartY)", "the ground below somebody, measured again in every frame, and the game goes on while it saves", (name, a, b) => Near(a, b, 5)),
      Every("obj", "oCNpc", "bbox", "a body falls down once more after a load, see oCNpc/dead above: only its height is another one", (name, a, b) => Lies(a, b)),
      Every("obj", "oCNpc", @"ai\.headY", "as above, the top of that box", (name, a, b) => Near(a, b, 40)),
      Every("obj", "oCItem", "pos|rot|bbox", "a thing that still falls or slides, some frames later", (name, a, b) => Near(a, b, .5)),
      Every("obj", "zCWaypoint", "position", "every load puts the points on the ground again, and that rounds", (name, a, b) => Near(a, b, .01)),
      Every("variable", "", ".*", "a field of a script class: the engine writes whatever was in memory", (name, a, b) => name.Contains(".")),
      R("obj", Asleep, "bbox", "as above: measured again when somebody wakes up"),
      Saved("obj", Asleep, @"ai\..*|slot\[\]\.vob\.(bbox|pos|rot)|events\..*|startNewRoutine|next\.valid", "as when it was saved: oCNpc::Enable 0x745D40 measures them again when somebody wakes up"),
      Every("obj", "zCVob|zCPFXControler", "bbox", "a cloud of particles has another size in every frame", (name, a, b) => name.Contains(".pfx") || name.StartsWith("zCPFXControler")),
      Every("obj", "zCVob", "rot", "the engine turns what hangs on a fire once more with every frame or savegame and rounds: it grows by one part in 2000", (name, a, b) => name.Contains(".pfx") && Near(a, b, Math.Max(.01, .002 * Largest(a)))),
      Saved("obj", "zCVob", "pos|bbox", "as below. A flame far away from its owner goes a tenth of the way further each time", (name, a, b) => name.Contains(".pfx") && Far(a, b)),
      Saved("obj", ".*", "rot|pos|bbox", "every load of the engine turns what hangs on another object once more and rounds, ours leaves it as it was saved", (name, a, b) => Near(a, b, name.StartsWith("zCVobLight") ? 100 : .5)),
      Every("obj", "zCSkyControler_Outdoor", "masterTime", "a savegame knows the hour to the minute. The picture of the next save already draws the sky of that hour, after a load of the engine it stays empty", (name, a, b) => Near(a, b, .001) || Near(a, b == "1" ? "0" : b, .001) || Near(a == "1" ? "0" : a, b, .001)),   // noon is 0 and 1
      Every("obj", "zCSkyControler_Outdoor", "rainWeight", "it begins to rain, a little more with every picture", (name, a, b) => Near(a, b, .02)),
      Every("obj", "oCNpc", @"body\.velocity", "as above, of the lamb that slides off a sheep", (name, a, b) => Slides(name) && SameLength(a, b)),
      Saved("obj", ".*", "rot", "as above, for a matrix that scripts have made thousands long", (name, a, b) => Largest(a) > 100 && Near(a, b, 5e-4 * Largest(a))),
      R("obj", Asleep, "inventoryPacked", "the same things in another order: the scripts of Archolos sort a bag themselves once they have hooked 0x7093D6", (name, a, b) => name == "oCNpc:ITEM_HELPER_INST" && SameThings(a, b)),
      Saved("obj", Asleep, @"inventory(\[\].*|Packed)?", "written back as it was read; the engine drops a loose weapon of somebody asleep with a load and a save"),
      Every("vob|obj", ".*", ".*", "the same one, which has moved a few steps", SameOne),
      Every("vob", "oCNpc|zCMover|zCVobAnimate", "leaves", "the parts of the world that it touches: it moves, and one is still the same", (name, a, b) => a.Split(';').Intersect(b.Split(';')).Any()),
      Every("vob", "oCNpc", @"mag_book\.MAG_HEIGHT", "how high the runes float, measured from the pose of this moment"),
      Every("vob", ".*", "trafoObjToWorld|bbox3D", "one step of rounding", Rounded),
      Every("vob", "oCNpc/dead", @"model\..*|ai\..*|em\..*|bbox3D|leaves", "a load lets a body fall down once more, and how far it is by now is chance, with the engine as well"),
      Every("vob", "oCNpc.*", @"em\[\]\.timer", "whatever was in memory: no constructor of oCMsgMovement sets it, 0x765650 to 0x765C00, and two loads of the engine differ as well"),
      Every("vob", "oCNpc/dead", "groundPoly", "the piece of ground below such a body, whose box is another one while it falls", (name, a, b) => a != "-" && b != "-"),
      Every("vob", "oCNpc/dead", "trafoObjToWorld", "a body falls down after a load, as above", (name, a, b) => a.Split(',') is var x && b.Split(',') is var y && x[3] == y[3] && x[11] == y[11] && Near(x[7], y[7], 150)),
      R("obj", "oCNpc.*", @"inventory\[\]\.flags", "whether a thing in a bag is drawn, which it never is", (name, a, b) => a.Length == 6 && b.Length == 6 && a.Remove(5) == b.Remove(5)),
      Every("obj", ".*", "rot|bbox|pos", "one step of rounding", Rounded),
      Saved("obj", "oCNpc", @"slot\[\]\.vob\.(bbox|pos|rot)", "the place of a thing that is worn but not drawn; it is set when it is"),
      Saved("vob|obj", "oCNpc.*", "activeOverlays|overlay", "scripts give it to two kinds of scavengers, but the engine keeps it for the kind that asks first, 0x5788AF: after its load the first one in the savegame", FellDown),
      Every("vob", "oCNpc.*", @"model\.nodes", "the scripts of Archolos draw the body of a skeleton with every load, SKE_BODY_NEW_WARRIOR_01 to 03, and each has other parts: two games without the plugin gave two", (name, a, b) => name.Contains("SKELETON")),
      Every("vob", "oCNpc.*", "activeOverlays", "the scripts of Archolos draw lots at every load for how well a skeleton fights with one hand: two loads of the engine gave them differently", (name, a, b) => name.Contains("SKELETON") && Regex.Replace(a, @"^\d+:|;?HUMANS_1HST\d\.MDS", "") == Regex.Replace(b, @"^\d+:|;?HUMANS_1HST\d\.MDS", "")),
      Every("picture", "", "cells", "drawn again for every savegame: leaves and people move", (name, a, b) => Near(a, b, 40)),
    };

    /// <summary>The scripts of Archolos hook the engine only once a savegame is loaded, so its later loads give items other numbers than the first one.</summary>
    public static readonly Rule FirstLoad = R(".*", ".*", ".*", "the same as after the first load of a game without the plugin");

    /// <summary>Exactly one for each trigger that waited in the savegame: zCTrigger::Unarchive 0x610CC4 counts who set it off and forgets him, ours gives that back.</summary>
    public static readonly Rule Waiting = R("vob", ".*", "refs", "the engine has lost him once for each trigger that waited, 0x610CC4; ours has not");

    /// <summary>On a map that was entered and never loaded, being as before the save is right as well.</summary>
    static readonly List<Rule> FirstVisit = new List<Rule>
    {
      R("vob", Asleep, @"visual|anictrl|human_ai|callback_ai|castDynShadow|blood\w*|divectr|divetime|swimtime|fallDownDamage|fightRange\w*|m_poCollisionObject|m_zBias|mag_book\.model|selfDist|speedTurn|activeOverlays|effectList|refs",
        "a load gives whoever has something in a hand a body at once: oCNpc::Unarchive 0x748327. The others get it when they wake up"),
      R("obj", Asleep, @"flags|ai|overlays?|slot\[\]\.vob\.itemFlags", "the same body"),
      R("vob", Asleep, @"state\.nextState\.(index|loop|end)", "no next state: a script that makes somebody leaves 0 there, a file says -1", (name, a, b) => a == "-1" && b == "-"),
      R("vob", "oCVisualFX|zCVobLight", "MISSING", "the effect of such a body, which is nowhere yet", (name, a, b) => name.EndsWith("@0,0,0")),
      R("vob", "oCItem", "effectVob", "the glow of what such a body wears", (name, a, b) => name.StartsWith("npc:")),
      R("way", "", "cost", "measured before the points were put on the ground, and again with a load"),
    };

    static Rule R(string section, string type, string field, string reason, Func<string, string, string, bool> test = null) =>
      new Rule { Section = section, Class = type, Field = field, Reason = reason, Test = test };
    static Rule Every(string section, string type, string field, string reason, Func<string, string, string, bool> test = null)
    {
      var rule = R(section, type, field, reason, test);
      rule.Always = true;
      return rule;
    }
    static readonly Regex Chosen = new Regex("_SQ301_GUARD|_FAKEHERO");
    static Rule Saved(string section, string type, string field, string reason, Func<string, string, string, bool> test = null)
    {
      var rule = R(section, type, field, reason, test);
      rule.AsSaved = true;
      return rule;
    }

    static Rule Moves(string section, string type, string field, string reason, Func<string, string, string, bool> test = null)
    {
      var rule = R(section, type, field, reason, test);
      rule.Moving = true;
      return rule;
    }

    static readonly ConcurrentDictionary<(string, string, string), List<Rule>> known = new ConcurrentDictionary<(string, string, string), List<Rule>>();

    /// <summary>firstVisit: the map was never loaded, and the value is the one from the time of the save.</summary>
    public static Rule For(Change c, bool asSaved, bool moving, bool firstVisit = false, bool kept = true) =>
      Covering(c).Where(r => kept || r.Always).Concat(firstVisit && kept ? FirstVisit.Where(r => Covers(r, c)) : new Rule[0])
        .FirstOrDefault(r => (asSaved || !r.AsSaved) && (moving || !r.Moving) && (r.Test == null || r.Test(c.Name, c.Before, c.After)));

    /// <summary>Is there a rule at all, so that this field may differ now and then?</summary>
    public static bool Covered(string section, string type, string field) => Covering(new Change { Section = section, Class = type, Field = field }).Any(r => r.Field != ".*");

    static List<Rule> Covering(Change c) => known.GetOrAdd((c.Section, c.Class, c.Plain), _ => All.Where(r => Covers(r, c)).ToList());

    static bool Covers(Rule r, Change c) => Whole(r.Section, c.Section) && (Whole(r.Class, c.Class) || Whole(r.Class, c.Class.Replace("/dead", ""))) && Whole(r.Field, c.Plain);

    static bool Whole(string pattern, string text) => Regex.IsMatch(text, "^(?:" + pattern + ")$");

    /// <summary>"3:a;b;c", the same members in another order.</summary>
    internal static bool Reordered(string a, string b)
    {
      string[] x = a.Substring(a.IndexOf(':') + 1).Split(';'), y = b.Substring(b.IndexOf(':') + 1).Split(';');
      return x.Length == y.Length && Snapshot.Without(x, y).Count == 0;
    }

    /// <summary>The same overlays but for this one.</summary>
    internal static bool FellDown(string name, string a, string b)
    {
      string Rest(string list) => string.Join(";", list.Substring(list.IndexOf(':') + 1).Split(';').Where(o => o != "SCAVENGER_FELLDOWN.MDS" && o != "" && o != "-"));
      return Reordered(Rest(a), Rest(b));
    }

    /// <summary>"A:1,B:2" in any order.</summary>
    internal static bool SameThings(string a, string b) => a.Split(',').OrderBy(x => x, StringComparer.Ordinal).SequenceEqual(b.Split(',').OrderBy(x => x, StringComparer.Ordinal));

    /// <summary>Two matrices that differ only in the turn.</summary>
    internal static bool SamePlace(string name, string a, string b)
    {
      string[] x = a.Split(','), y = b.Split(',');
      return x.Length == 16 && y.Length == 16 && new[] { 3, 7, 11 }.All(i => x[i] == y[i]);
    }

    /// <summary>Some frames further, 10 cm at most.</summary>
    internal static bool Walked(string name, string a, string b)
    {
      string[] x = a.Split(','), y = b.Split(',');
      return Near(a, b, x.Length == 9 ? .2 : 10) && (x.Length != 16 || Enumerable.Range(0, 16).Where(i => i % 4 != 3).All(i => Near(x[i], y[i], .2)));
    }

    /// <summary>"@npc:WOLF@1,2,3", the same name less than half a metre away. A lamp that hangs far from its owner swings further.</summary>
    internal static bool SameOne(string name, string a, string b)
    {
      int x = a.LastIndexOf('@'), y = b.LastIndexOf('@');
      return x > 0 && x == y && a.Substring(0, x) == b.Substring(0, y) && (Near(a.Substring(x + 1), b.Substring(y + 1), a.StartsWith("zCVobLight") ? 100 : 50) || a.Contains(".pfx@") && Far(a.Substring(x + 1), b.Substring(y + 1)));
    }

    /// <summary>At most an eighth of the way from the middle of the world, in every direction.</summary>
    internal static bool Far(string a, string b) =>
      a.Split(',').Zip(b.Split(','), (x, y) => Near(x, y, 50) || double.TryParse(x, NumberStyles.Float, CultureInfo.InvariantCulture, out double v) && Near(x, y, Math.Abs(v) / 8)).All(near => near);

    /// <summary>Two things of any name in one place.</summary>
    internal static bool OnePlace(string name, string a, string b) => a.Contains("@") && b.Contains("@") && Near(a.Substring(a.LastIndexOf('@') + 1), b.Substring(b.LastIndexOf('@') + 1), 5);

    /// <summary>"2 gone: a;b"</summary>
    internal static IEnumerable<string> Listed(string members) => members.Contains(":") ? members.Substring(members.IndexOf(':') + 1).Split(';').Select(n => n.Trim()).Where(n => n != "") : new string[0];

    static bool Same(string a, string b, string pattern) => Regex.IsMatch(a, pattern) && Regex.IsMatch(b, pattern);

    /// <summary>The bytes of an object, equal but for some rounding in the box: six numbers behind the first four bytes.</summary>
    internal static bool SameButBox(string name, string a, string b)
    {
      const int From = 8, To = From + 48;
      if (a.Length != b.Length || a.Length < To || a.Remove(From, To - From) != b.Remove(From, To - From)) return false;
      float At(string s, int i) => BitConverter.ToSingle(Enumerable.Range(0, 4).Select(k => Convert.ToByte(s.Substring(i + 2 * k, 2), 16)).ToArray(), 0);
      return Enumerable.Range(0, 6).All(i => Math.Abs(At(a, From + 8 * i) - At(b, From + 8 * i)) < .1);
    }

    /// <summary>The last digits that a float still holds, next to the largest number of the row.</summary>
    internal static bool Rounded(string name, string a, string b) =>
      Near(a, b, 5e-7 * Math.Max(20, Largest(a)));
    static double Largest(string row) => row.Split(',').Max(n => double.TryParse(n, NumberStyles.Float, CultureInfo.InvariantCulture, out double v) ? Math.Abs(v) : 0);
    /// <summary>The same bytes but for the float behind the first one, half a second at most.</summary>
    static bool SameButWait(string a, string b)
    {
      float Wait(string hex) => BitConverter.ToSingle(Enumerable.Range(1, 4).Select(i => Convert.ToByte(hex.Substring(2 * i, 2), 16)).ToArray(), 0);
      return a.Length == b.Length && a.Length > 10 && a.Remove(2, 8) == b.Remove(2, 8) && Wait(a) > 0 && Wait(b) > 0 && Math.Abs(Wait(a) - Wait(b)) <= 500;
    }
    static bool Slides(string name) => name.Contains("LAMB_VILLAGE_01");
    /// <summary>A place or a box less than 20 cm away. A speed has three numbers, and both have to be pushed.</summary>
    static bool Pushed(string a, string b)
    {
      string[] x = a.Split(','), y = b.Split(',');
      if (x.Length == 3) return a != "-" && b != "-";
      return x.Length == y.Length && Enumerable.Range(0, x.Length).Where(i => x.Length != 16 || i % 4 == 3).All(i => Near(x[i], y[i], 20));
    }
    static bool SameLength(string a, string b) => Near(Length(a), Length(b), .01 * Math.Max(1, Largest(a)));
    static string Length(string row) => Math.Sqrt(row.Split(',').Sum(n => double.TryParse(n, NumberStyles.Float, CultureInfo.InvariantCulture, out double v) ? v * v : 0)).ToString(CultureInfo.InvariantCulture);

    static string NoDeath(string overlays) => string.Join(";", Regex.Replace(overlays, @"^\d+:", "").Split(';').Where(o => !o.StartsWith("ZOMBIE_DEAD_")).OrderBy(o => o, StringComparer.Ordinal));
    /// <summary>One of them has all overlays of the other, and more of those for a skill with a weapon.</summary>
    static bool Skilled(string a, string b)
    {
      string[] x = Overlays(a), y = Overlays(b);
      return (!x.Except(y).Any() || !y.Except(x).Any()) && x.Except(y).Concat(y.Except(x)).All(o => Regex.IsMatch(o, @"^HUMANS_(1HS|2HS|BOW|CBOW)T[12]\.MDS$"));
    }
    static string[] Overlays(string row) => Regex.Replace(row, @"^\d+:", "").Split(';');
    static string DeathOf(string overlays) => Regex.Match(overlays, @"ZOMBIE_DEAD_(RED|YELLOW)\.MDS(;ZOMBIE_DEAD_(RED|YELLOW)\.MDS)?").Value;
    /// <summary>Two boxes on the same ground plan, one of them no higher and no lower than the other.</summary>
    static bool Lies(string a, string b)
    {
      string[] p = a.Split(','), q = b.Split(',');
      if (p.Length != 6 || q.Length != 6 || new[] { 0, 2, 3, 5 }.Any(i => !Near(p[i], q[i], .01))) return false;
      double[] x = Array.ConvertAll(p, n => double.Parse(n, CultureInfo.InvariantCulture)), y = Array.ConvertAll(q, n => double.Parse(n, CultureInfo.InvariantCulture));
      return x[1] <= y[1] && x[4] >= y[4] || y[1] <= x[1] && y[4] >= x[4];
    }
    internal static bool Near(string a, string b, double most)
    {
      string[] x = a.Split(','), y = b.Split(',');
      return x.Length == y.Length && x.Zip(y, (u, v) => double.TryParse(u, NumberStyles.Float, CultureInfo.InvariantCulture, out double p)
        && double.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out double q) && Math.Abs(p - q) <= most).All(good => good);
    }
  }
}
