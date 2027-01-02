META
{
  Parser = Menu;
  After = zUnionMenu.d;
  Namespace = zFastSaveLoad;
};

// Made by cargo xtask menu from menu\menu.toml, so changes here get lost. https://github.com/Mimikkk/gothic-union-fastsave

const int Row_PY = 1250;
const int Row_DY = 340;
var int Row;
var int Polish;    // set by the DLL

func string Text(var string english, var string inPolish)
{
  if (Polish)
  {
    return inPolish;
  };
  return english;
};

prototype C_PAGE(C_MENU)
{
  C_MENU_DEF();
  backpic    = MENU_BACK_PIC;
  items[0]   = "";
  items[100] = "zFastSaveLoad:MenuItem_Back";
  flags      = flags | MENU_SHOW_INFO;
};

instance MenuItem_Back(C_MENU_ITEM_DEF)
{
  backpic        = "";
  text[0]        = Text("Back", "Wstecz");
  posx           = 0;
  posy           = 6500;
  dimx           = 8192;
  dimy           = 600;
  onselaction[0] = SEL_ACTION_BACK;
  flags          = flags | IT_TXT_CENTER;
};

prototype C_TITLE(C_MENU_ITEM)
{
  C_MENU_ITEM_DEF();
  type  = MENU_ITEM_TEXT;
  posx  = 0;
  posy  = 450;
  dimx  = 8100;
  flags = flags & ~IT_SELECTABLE;
  flags = flags | IT_TXT_CENTER;
};

prototype C_NAME(C_MENU_ITEM)
{
  C_MENU_ITEM_DEF();
  backpic        = "";
  fontname       = MENU_FONT_SMALL;
  posx           = 1000;
  posy           = Row_PY + Row_DY * Row;
  dimx           = 6200;
  dimy           = 320;
  flags          = flags | IT_EFFECTS_NEXT;
  onselaction[0] = SEL_ACTION_UNDEF;
};

prototype C_VALUE(C_MENU_ITEM)
{
  C_MENU_ITEM_DEF();
  backpic  = MENU_CHOICE_BACK_PIC;
  type     = MENU_ITEM_CHOICEBOX;
  fontname = MENU_FONT_SMALL;
  posx     = 5700;
  posy     = Row_PY + Row_DY * Row;
  dimx     = 1500;
  dimy     = 300;
  flags    = flags & ~IT_SELECTABLE;
  flags    = flags | IT_TXT_CENTER;
  onchgsetoptionsection = "ZFASTSAVELOAD";
};

prototype C_LINK(C_MENU_ITEM)
{
  C_MENU_ITEM_DEF();
  backpic        = "";
  fontname       = MENU_FONT_SMALL;
  posx           = 1000;
  posy           = Row_PY + Row_DY * Row;
  dimx           = 6200;
  dimy           = 320;
  onselaction[0] = SEL_ACTION_STARTMENU;
};

// The page "Mimikkk plugins" is in zMimikkk.d, which all plugins of Mimikkk bring along
instance MenuItem_Mimikkk_FastSave(C_LINK)
{
  Row              = 1;
  posy             = Row_PY + Row_DY;
  fontname         = MENU_FONT_DEFAULT;
  posx             = 0;
  dimx             = 8100;
  dimy             = 600;
  flags            = flags | IT_TXT_CENTER;
  text[0]          = "Fast Save";
  text[1]          = Text("Faster loading and saving", "Szybsze wczytywanie i zapisywanie");
  onselaction_s[0] = "zFastSaveLoad:Menu_Main";
};

instance Menu_Main(C_PAGE)
{
  Menu_SearchItems("ZFASTSAVELOAD:MENUITEM_MAIN_*");
};

instance MenuItem_Main_Title(C_TITLE)
{
  text[0] = Text("FAST SAVE", "FAST SAVE");
};

instance MenuItem_Main_LoadNotice(C_NAME)
{
  Row     = 0;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("While loading", "Podczas wczytywania");
  text[1] = Text("The loading screen, or only a sign. Safe.", "Ekran ³adowania albo sam napis. Bezpieczne.");
};

instance MenuItem_Main_LoadNotice_Value(C_VALUE)
{
  onchgsetoption = "LoadNotice";
  text[0]        = Text("Screen|Sign", "Ekran|Napis");
};

instance MenuItem_Main_DeathLoad(C_NAME)
{
  Row     = 1;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Space after dying", "Spacja po œmierci");
  text[1] = Text("Space loads the newest save, arrows choose. Safe.", "Spacja wczytuje, strza³ki wybieraj¹. Bezpieczne.");
};

instance MenuItem_Main_DeathLoad_Value(C_VALUE)
{
  onchgsetoption = "DeathLoad";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_SaveNotice(C_NAME)
{
  Row     = 2;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Sign after saving", "Napis po zapisie");
  text[1] = Text("Says that the save is complete. Safe.", "Mówi, ¿e zapis jest gotowy. Bezpieczne.");
};

instance MenuItem_Main_SaveNotice_Value(C_VALUE)
{
  onchgsetoption = "SaveNotice";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_SaveWhilePlaying(C_NAME)
{
  Row     = 3;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Play on while saving", "Graj dalej podczas zapisu");
  text[1] = Text("Off: the game waits until the save is complete.", "Wy³.: gra stoi, a¿ zapis bêdzie gotowy.");
};

instance MenuItem_Main_SaveWhilePlaying_Value(C_VALUE)
{
  onchgsetoption = "SaveWhilePlaying";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_KeepPreviousSave(C_NAME)
{
  Row     = 4;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Keep the previous save", "Zachowaj poprzedni zapis");
  text[1] = Text("The older save stays on the disk. Leave it on.", "Starszy zapis zostaje na dysku. Lepiej zostawiæ.");
};

instance MenuItem_Main_KeepPreviousSave_Value(C_VALUE)
{
  onchgsetoption = "KeepPreviousSave";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_FastKeepWorld(C_NAME)
{
  Row     = 5;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Keep the world", "Zachowaj œwiat");
  text[1] = Text("Much faster reloads. Experimental.", "Du¿o szybsze wczytanie. Eksperymentalne.");
};

instance MenuItem_Main_FastKeepWorld_Value(C_VALUE)
{
  onchgsetoption = "FastKeepWorld";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_FastKeepObjects(C_NAME)
{
  Row     = 6;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Keep decorations", "Zachowaj dekoracje");
  text[1] = Text("Reloads keep trees and houses. Safe to switch off.", "Nie buduje od nowa drzew i domów. Mo¿na wy³¹czyæ.");
};

instance MenuItem_Main_FastKeepObjects_Value(C_VALUE)
{
  onchgsetoption = "FastKeepObjects";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_WorldCacheFile(C_NAME)
{
  Row     = 7;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("File for each world", "Plik dla ka¿dego œwiata");
  text[1] = Text("Faster loads from the menu. Safe to switch off.", "Szybsze wczytanie z menu. Mo¿na wy³¹czyæ.");
};

instance MenuItem_Main_WorldCacheFile_Value(C_VALUE)
{
  onchgsetoption = "WorldCacheFile";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_FixSkyCrash(C_NAME)
{
  Row     = 8;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Fix for a crash of the sky", "Poprawka awarii nieba");
  text[1] = Text("Repairs a crash of the engine. Leave it on.", "Naprawia awariê silnika. Zostaw w³¹czone.");
};

instance MenuItem_Main_FixSkyCrash_Value(C_VALUE)
{
  onchgsetoption = "FixSkyCrash";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_FixScriptReads(C_NAME)
{
  Row     = 9;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Fix for a crash of scripts", "Poprawka awarii skryptów");
  text[1] = Text("Repairs a rare crash while loading. Leave it on.", "Naprawia rzadk¹ awariê przy wczytywaniu. Zostaw.");
};

instance MenuItem_Main_FixScriptReads_Value(C_VALUE)
{
  onchgsetoption = "FixScriptReads";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Main_ToLoading1(C_LINK)
{
  Row              = 11;
  posy             = Row_PY + Row_DY * Row;
  text[0]          = Text("Loading 1 ...", "Wczytywanie 1 ...");
  text[1]          = Text("Single speedups, to look for a problem.", "Pojedyncze przyspieszenia, do szukania problemu.");
  onselaction_s[0] = "zFastSaveLoad:Menu_Loading1";
};

instance MenuItem_Main_ToLoading2(C_LINK)
{
  Row              = 12;
  posy             = Row_PY + Row_DY * Row;
  text[0]          = Text("Loading 2 ...", "Wczytywanie 2 ...");
  text[1]          = Text("Single speedups, to look for a problem.", "Pojedyncze przyspieszenia, do szukania problemu.");
  onselaction_s[0] = "zFastSaveLoad:Menu_Loading2";
};

instance MenuItem_Main_ToRest(C_LINK)
{
  Row              = 13;
  posy             = Row_PY + Row_DY * Row;
  text[0]          = Text("Saving and playing ...", "Zapis i gra ...");
  text[1]          = Text("Single speedups, to look for a problem.", "Pojedyncze przyspieszenia, do szukania problemu.");
  onselaction_s[0] = "zFastSaveLoad:Menu_Rest";
};

instance Menu_Loading1(C_PAGE)
{
  Menu_SearchItems("ZFASTSAVELOAD:MENUITEM_LOADING1_*");
};

instance MenuItem_Loading1_Title(C_TITLE)
{
  text[0] = Text("LOADING 1", "WCZYTYWANIE 1");
};

instance MenuItem_Loading1_FastFileRead(C_NAME)
{
  Row     = 0;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Read files in blocks", "Czytanie plików blokami");
  text[1] = Text("Fewer and larger reads. Safe.", "Mniej odczytów, za to wiêkszych. Bezpieczne.");
};

instance MenuItem_Loading1_FastFileRead_Value(C_VALUE)
{
  onchgsetoption = "FastFileRead";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastLineRead(C_NAME)
{
  Row     = 1;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Read lines at once", "Czytanie ca³ych linii");
  text[1] = Text("Text is not read letter by letter. Safe.", "Nie czyta litera po literze. Bezpieczne.");
};

instance MenuItem_Loading1_FastLineRead_Value(C_VALUE)
{
  onchgsetoption = "FastLineRead";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastSkip(C_NAME)
{
  Row     = 2;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Skip unused text", "Pomijanie zbêdnego tekstu");
  text[1] = Text("Jumps over text that is not needed. Safe.", "Przeskakuje niepotrzebny tekst. Bezpieczne.");
};

instance MenuItem_Loading1_FastSkip_Value(C_VALUE)
{
  onchgsetoption = "FastSkip";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastBufferRead(C_NAME)
{
  Row     = 3;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Read from memory", "Czytanie z pamiêci");
  text[1] = Text("Reads data in memory in one piece. Safe.", "Czyta dane w pamiêci w jednym kawa³ku. Bezpieczne.");
};

instance MenuItem_Loading1_FastBufferRead_Value(C_VALUE)
{
  onchgsetoption = "FastBufferRead";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastWords(C_NAME)
{
  Row     = 4;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Split words", "Dzielenie na s³owa");
  text[1] = Text("Splits lines into words faster. Safe.", "Szybciej dzieli linie na s³owa. Bezpieczne.");
};

instance MenuItem_Loading1_FastWords_Value(C_VALUE)
{
  onchgsetoption = "FastWords";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastStringMap(C_NAME)
{
  Row     = 5;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Names of properties", "Nazwy w³aœciwoœci");
  text[1] = Text("Finds the names in a save faster. Safe.", "Szybciej znajduje nazwy w zapisie. Bezpieczne.");
};

instance MenuItem_Loading1_FastStringMap_Value(C_VALUE)
{
  onchgsetoption = "FastStringMap";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastFileExists(C_NAME)
{
  Row     = 6;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Missing files", "Brakuj¹ce pliki");
  text[1] = Text("Remembers which files do not exist. Safe.", "Pamiêta, których plików nie ma. Bezpieczne.");
};

instance MenuItem_Loading1_FastFileExists_Value(C_VALUE)
{
  onchgsetoption = "FastFileExists";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastLoadCopy(C_NAME)
{
  Row     = 7;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Copy the save aside", "Kopiowanie zapisu obok");
  text[1] = Text("Another thread copies the files of the save. Safe.", "Pliki zapisu kopiuje drugi w¹tek. Bezpieczne.");
};

instance MenuItem_Loading1_FastLoadCopy_Value(C_VALUE)
{
  onchgsetoption = "FastLoadCopy";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastInfoSort(C_NAME)
{
  Row     = 8;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("List of dialogs", "Lista dialogów");
  text[1] = Text("Sorts the dialogs only once. Safe.", "Sortuje dialogi tylko raz. Bezpieczne.");
};

instance MenuItem_Loading1_FastInfoSort_Value(C_VALUE)
{
  onchgsetoption = "FastInfoSort";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastInventoryLoad(C_NAME)
{
  Row     = 9;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Inventories", "Ekwipunki");
  text[1] = Text("Fewer searches for items. Safe.", "Mniej szukania przedmiotów. Bezpieczne.");
};

instance MenuItem_Loading1_FastInventoryLoad_Value(C_VALUE)
{
  onchgsetoption = "FastInventoryLoad";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastItemScripts(C_NAME)
{
  Row     = 10;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Scripts of items", "Skrypty przedmiotów");
  text[1] = Text("One run for each kind of item. Safe.", "Raz na rodzaj przedmiotu. Bezpieczne.");
};

instance MenuItem_Loading1_FastItemScripts_Value(C_VALUE)
{
  onchgsetoption = "FastItemScripts";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastScriptHooks(C_NAME)
{
  Row     = 11;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Script hooks of items", "Dodatki skryptów");
  text[1] = Text("Checks what mods add faster. Safe.", "Szybciej sprawdza dodatki modów. Bezpieczne.");
};

instance MenuItem_Loading1_FastScriptHooks_Value(C_VALUE)
{
  onchgsetoption = "FastScriptHooks";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastWaypointLoad(C_NAME)
{
  Row     = 12;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Waypoints while loading", "Punkty trasy z pliku");
  text[1] = Text("Puts the waypoints in order once. Safe.", "Uk³ada punkty trasy tylko raz. Bezpieczne.");
};

instance MenuItem_Loading1_FastWaypointLoad_Value(C_VALUE)
{
  onchgsetoption = "FastWaypointLoad";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading1_FastFirstPicture(C_NAME)
{
  Row     = 13;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Picture without waiting", "Obraz bez czekania");
  text[1] = Text("Half a second less after a load. Safe.", "Pó³ sekundy mniej po wczytaniu. Bezpieczne.");
};

instance MenuItem_Loading1_FastFirstPicture_Value(C_VALUE)
{
  onchgsetoption = "FastFirstPicture";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance Menu_Loading2(C_PAGE)
{
  Menu_SearchItems("ZFASTSAVELOAD:MENUITEM_LOADING2_*");
};

instance MenuItem_Loading2_Title(C_TITLE)
{
  text[0] = Text("LOADING 2", "WCZYTYWANIE 2");
};

instance MenuItem_Loading2_FastGroundTraces(C_NAME)
{
  Row     = 0;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Ground below objects", "Pod³o¿e pod obiektami");
  text[1] = Text("Remembers where the ground is. Safe.", "Pamiêta, gdzie jest pod³o¿e. Bezpieczne.");
};

instance MenuItem_Loading2_FastGroundTraces_Value(C_VALUE)
{
  onchgsetoption = "FastGroundTraces";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastLightCache(C_NAME)
{
  Row     = 1;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Memory of lights", "Pamiêæ œwiate³");
  text[1] = Text("Does not empty what is empty. Safe.", "Nie czyœci tego, co puste. Bezpieczne.");
};

instance MenuItem_Loading2_FastLightCache_Value(C_VALUE)
{
  onchgsetoption = "FastLightCache";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastLightPolys(C_NAME)
{
  Row     = 2;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Reach of lights", "Zasiêg œwiate³");
  text[1] = Text("Computes it once instead of three times. Safe.", "Liczy go raz zamiast trzy razy. Bezpieczne.");
};

instance MenuItem_Loading2_FastLightPolys_Value(C_VALUE)
{
  onchgsetoption = "FastLightPolys";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastRayTree(C_NAME)
{
  Row     = 3;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Search trees", "Drzewa wyszukiwania");
  text[1] = Text("Builds them faster. Safe.", "Szybciej je buduje. Bezpieczne.");
};

instance MenuItem_Loading2_FastRayTree_Value(C_VALUE)
{
  onchgsetoption = "FastRayTree";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastRayCacheList(C_NAME)
{
  Row     = 4;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("List of traces", "Lista promieni");
  text[1] = Text("Removes characters without a search. Safe.", "Usuwa postacie bez szukania. Bezpieczne.");
};

instance MenuItem_Loading2_FastRayCacheList_Value(C_VALUE)
{
  onchgsetoption = "FastRayCacheList";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastZoneSort(C_NAME)
{
  Row     = 5;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Zones of sound and fog", "Strefy dŸwiêku i mg³y");
  text[1] = Text("Sorts them faster. Safe.", "Szybciej je sortuje. Bezpieczne.");
};

instance MenuItem_Loading2_FastZoneSort_Value(C_VALUE)
{
  onchgsetoption = "FastZoneSort";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastVarReset(C_NAME)
{
  Row     = 6;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Script variables", "Zmienne skryptów");
  text[1] = Text("Clears old references faster. Safe.", "Szybciej czyœci stare odwo³ania. Bezpieczne.");
};

instance MenuItem_Loading2_FastVarReset_Value(C_VALUE)
{
  onchgsetoption = "FastVarReset";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastNpcDelete(C_NAME)
{
  Row     = 7;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Remove characters", "Usuwanie postaci");
  text[1] = Text("Does not load their models first. Safe.", "Nie wczytuje najpierw ich modeli. Bezpieczne.");
};

instance MenuItem_Loading2_FastNpcDelete_Value(C_VALUE)
{
  onchgsetoption = "FastNpcDelete";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastListRemove(C_NAME)
{
  Row     = 8;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Items of new characters", "Przedmioty nowych postaci");
  text[1] = Text("Fewer searches in long lists. Safe.", "Mniej szukania w d³ugich listach. Bezpieczne.");
};

instance MenuItem_Loading2_FastListRemove_Value(C_VALUE)
{
  onchgsetoption = "FastListRemove";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastRoutines(C_NAME)
{
  Row     = 9;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Daily routines", "Plany dnia");
  text[1] = Text("Finds the routine of a character at once. Safe.", "Od razu znajduje plan dnia postaci. Bezpieczne.");
};

instance MenuItem_Loading2_FastRoutines_Value(C_VALUE)
{
  onchgsetoption = "FastRoutines";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastAniSearch(C_NAME)
{
  Row     = 10;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Animations by name", "Animacje po nazwie");
  text[1] = Text("Uses a table. Safe.", "Korzysta z tabeli. Bezpieczne.");
};

instance MenuItem_Loading2_FastAniSearch_Value(C_VALUE)
{
  onchgsetoption = "FastAniSearch";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Loading2_FastMeshLookup(C_NAME)
{
  Row     = 11;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Loaded meshes", "Wczytane siatki");
  text[1] = Text("Finds meshes that are already there. Safe.", "Znajduje siatki, które ju¿ s¹. Bezpieczne.");
};

instance MenuItem_Loading2_FastMeshLookup_Value(C_VALUE)
{
  onchgsetoption = "FastMeshLookup";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance Menu_Rest(C_PAGE)
{
  Menu_SearchItems("ZFASTSAVELOAD:MENUITEM_REST_*");
};

instance MenuItem_Rest_Title(C_TITLE)
{
  text[0] = Text("SAVING AND PLAYING", "ZAPIS I GRA");
};

instance MenuItem_Rest_FastBufferWrite(C_NAME)
{
  Row     = 0;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Write to memory", "Zapis do pamiêci");
  text[1] = Text("Saving: writes whole bytes. Safe.", "Zapis: pisze ca³e bajty. Bezpieczne.");
};

instance MenuItem_Rest_FastBufferWrite_Value(C_VALUE)
{
  onchgsetoption = "FastBufferWrite";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastSaveCopy(C_NAME)
{
  Row     = 1;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("No needless copies", "Bez zbêdnych kopii");
  text[1] = Text("Saving: copies fewer files. Safe.", "Zapis: kopiuje mniej plików. Bezpieczne.");
};

instance MenuItem_Rest_FastSaveCopy_Value(C_VALUE)
{
  onchgsetoption = "FastSaveCopy";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastFireSave(C_NAME)
{
  Row     = 2;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Fires stay lit", "Ognie siê pal¹");
  text[1] = Text("Saving: does not put out the fires. Safe.", "Zapis: nie gasi ognisk. Bezpieczne.");
};

instance MenuItem_Rest_FastFireSave_Value(C_VALUE)
{
  onchgsetoption = "FastFireSave";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastLogSave(C_NAME)
{
  Row     = 3;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Log of quests", "Dziennik zadañ");
  text[1] = Text("Saving: finds the entries faster. Safe.", "Zapis: szybciej znajduje wpisy. Bezpieczne.");
};

instance MenuItem_Rest_FastLogSave_Value(C_VALUE)
{
  onchgsetoption = "FastLogSave";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastHeap(C_NAME)
{
  Row     = 4;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Memory for small blocks", "Pamiêæ na ma³e bloki");
  text[1] = Text("Faster memory for loads and saves. Safe.", "Szybsza pamiêæ dla gry. Bezpieczne.");
};

instance MenuItem_Rest_FastHeap_Value(C_VALUE)
{
  onchgsetoption = "FastHeap";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastProtect(C_NAME)
{
  Row     = 5;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Memory protection", "Ochrona pamiêci");
  text[1] = Text("Leaves out needless calls. Safe.", "Pomija zbêdne wywo³ania. Bezpieczne.");
};

instance MenuItem_Rest_FastProtect_Value(C_VALUE)
{
  onchgsetoption = "FastProtect";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastNearestWaypoint(C_NAME)
{
  Row     = 6;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Nearest waypoint", "Najbli¿szy punkt trasy");
  text[1] = Text("Also makes playing smoother. Safe.", "Pomaga te¿ w p³ynnoœci gry. Bezpieczne.");
};

instance MenuItem_Rest_FastNearestWaypoint_Value(C_VALUE)
{
  onchgsetoption = "FastNearestWaypoint";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastSymbolLookup(C_NAME)
{
  Row     = 7;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Script symbols", "Symbole skryptów");
  text[1] = Text("Finds them by name faster. Safe.", "Szybciej znajduje je po nazwie. Bezpieczne.");
};

instance MenuItem_Rest_FastSymbolLookup_Value(C_VALUE)
{
  onchgsetoption = "FastSymbolLookup";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastClassLookup(C_NAME)
{
  Row     = 8;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Classes of objects", "Klasy obiektów");
  text[1] = Text("Finds them by name faster. Safe.", "Szybciej znajduje je po nazwie. Bezpieczne.");
};

instance MenuItem_Rest_FastClassLookup_Value(C_VALUE)
{
  onchgsetoption = "FastClassLookup";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastNameCompare(C_NAME)
{
  Row     = 9;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Compare names", "Porównywanie nazw");
  text[1] = Text("Faster comparison of names. Safe.", "Szybciej porównuje nazwy. Bezpieczne.");
};

instance MenuItem_Rest_FastNameCompare_Value(C_VALUE)
{
  onchgsetoption = "FastNameCompare";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastConcat(C_NAME)
{
  Row     = 10;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Put texts together", "£¹czenie tekstów");
  text[1] = Text("Asks for memory only once. Safe.", "Prosi o pamiêæ tylko raz. Bezpieczne.");
};

instance MenuItem_Rest_FastConcat_Value(C_VALUE)
{
  onchgsetoption = "FastConcat";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastUpper(C_NAME)
{
  Row     = 11;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("Capital letters", "Wielkie litery");
  text[1] = Text("Turns 16 letters at a time. Safe.", "Zamienia 16 liter naraz. Bezpieczne.");
};

instance MenuItem_Rest_FastUpper_Value(C_VALUE)
{
  onchgsetoption = "FastUpper";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};

instance MenuItem_Rest_FastMonitorLookup(C_NAME)
{
  Row     = 12;
  posy    = Row_PY + Row_DY * Row;
  text[0] = Text("List of monitors", "Lista monitorów");
  text[1] = Text("Asks Windows less often. Safe.", "Rzadziej pyta o nie Windows. Bezpieczne.");
};

instance MenuItem_Rest_FastMonitorLookup_Value(C_VALUE)
{
  onchgsetoption = "FastMonitorLookup";
  text[0]        = Text("Off|On", "Wy³.|W³.");
};
