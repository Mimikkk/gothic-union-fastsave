# Makes the menu "Union & Plugins" > "mimikkk" > "Fast Save", one file for each engine:  perl menu/menu.pl
# The texts are in code page 1250, like all Polish texts of the game.
# The files belong next to the DLL, in System\Autorun. Union reads them at every start.
use strict; use warnings; use utf8;
my ($G1, $G2, $BOTH) = (1, 2, 3);
my @onoff = ('Off|On', 'Wył.|Wł.');
# key, engines, English name, Polish name, English line, Polish line, choices (without: off and on)
my @pages = (
[ 'Main', 'FAST SAVE', 'FAST SAVE', [
  ['LoadNotice', $BOTH, 'While loading', 'Podczas wczytywania', 'The loading screen, or only a sign. Safe.', 'Ekran ładowania albo sam napis. Bezpieczne.', 'Screen|Sign', 'Ekran|Napis'],
  ['DeathLoad', $BOTH, 'Space after dying', 'Spacja po śmierci', 'Space loads the newest save, arrows choose. Safe.', 'Spacja wczytuje, strzałki wybierają. Bezpieczne.'],
  ['SaveNotice', $BOTH, 'Sign after saving', 'Napis po zapisie', 'Says that the save is complete. Safe.', 'Mówi, że zapis jest gotowy. Bezpieczne.'],
  ['SaveWhilePlaying', $BOTH, 'Play on while saving', 'Graj dalej podczas zapisu', 'Off: the game waits until the save is complete.', 'Wył.: gra stoi, aż zapis będzie gotowy.'],
  ['KeepPreviousSave', $BOTH, 'Keep the previous save', 'Zachowaj poprzedni zapis', 'The older save stays on the disk. Leave it on.', 'Starszy zapis zostaje na dysku. Lepiej zostawić.'],
  ['FastKeepWorld', $G2, 'Keep the world', 'Zachowaj świat', 'Much faster reloads. Experimental.', 'Dużo szybsze wczytanie. Eksperymentalne.'],
  ['FastKeepObjects', $BOTH, 'Keep decorations', 'Zachowaj dekoracje', 'Reloads keep trees and houses. Safe to switch off.', 'Nie buduje od nowa drzew i domów. Można wyłączyć.'],
  ['WorldCacheFile', $BOTH, 'File for each world', 'Plik dla każdego świata', 'Faster loads from the menu. Safe to switch off.', 'Szybsze wczytanie z menu. Można wyłączyć.'],
  ['FixSkyCrash', $BOTH, 'Fix for a crash of the sky', 'Poprawka awarii nieba', 'Repairs a crash of the engine. Leave it on.', 'Naprawia awarię silnika. Zostaw włączone.'],
]],
[ 'Loading1', 'LOADING 1', 'WCZYTYWANIE 1', [
  ['FastFileRead', $BOTH, 'Read files in blocks', 'Czytanie plików blokami', 'Fewer and larger reads.', 'Mniej odczytów, za to większych.'],
  ['FastLineRead', $BOTH, 'Read lines at once', 'Czytanie całych linii', 'Text is not read letter by letter.', 'Nie czyta litera po literze.'],
  ['FastSkip', $BOTH, 'Skip unused text', 'Pomijanie zbędnego tekstu', 'Jumps over text that is not needed.', 'Przeskakuje niepotrzebny tekst.'],
  ['FastBufferRead', $BOTH, 'Read from memory', 'Czytanie z pamięci', 'Reads data in memory in one piece.', 'Czyta dane w pamięci w jednym kawałku.'],
  ['FastWords', $BOTH, 'Split words', 'Dzielenie na słowa', 'Splits lines into words faster.', 'Szybciej dzieli linie na słowa.'],
  ['FastStringMap', $BOTH, 'Names of properties', 'Nazwy właściwości', 'Finds the names in a save faster.', 'Szybciej znajduje nazwy w zapisie.'],
  ['FastFileExists', $BOTH, 'Missing files', 'Brakujące pliki', 'Remembers which files do not exist.', 'Pamięta, których plików nie ma.'],
  ['FastLoadCopy', $BOTH, 'Copy the save aside', 'Kopiowanie zapisu obok', 'Another thread copies the files of the save.', 'Pliki zapisu kopiuje drugi wątek.'],
  ['FastInfoSort', $BOTH, 'List of dialogs', 'Lista dialogów', 'Sorts the dialogs only once.', 'Sortuje dialogi tylko raz.'],
  ['FastInventoryLoad', $BOTH, 'Inventories', 'Ekwipunki', 'Fewer searches for items.', 'Mniej szukania przedmiotów.'],
  ['FastItemScripts', $BOTH, 'Scripts of items', 'Skrypty przedmiotów', 'One run for each kind of item.', 'Raz na rodzaj przedmiotu.'],
  ['FastScriptHooks', $G2, 'Script hooks of items', 'Dodatki skryptów', 'Checks what mods add faster.', 'Szybciej sprawdza dodatki modów.'],
  ['FastWaypointLoad', $BOTH, 'Waypoints while loading', 'Punkty trasy z pliku', 'Puts the waypoints in order once.', 'Układa punkty trasy tylko raz.'],
  ['FastFirstPicture', $G2, 'Picture without waiting', 'Obraz bez czekania', 'Half a second less after a load.', 'Pół sekundy mniej po wczytaniu.'],
]],
[ 'Loading2', 'LOADING 2', 'WCZYTYWANIE 2', [
  ['FastGroundTraces', $BOTH, 'Ground below objects', 'Podłoże pod obiektami', 'Remembers where the ground is.', 'Pamięta, gdzie jest podłoże.'],
  ['FastLightCache', $BOTH, 'Memory of lights', 'Pamięć świateł', 'Does not empty what is empty.', 'Nie czyści tego, co puste.'],
  ['FastLightPolys', $G2, 'Reach of lights', 'Zasięg świateł', 'Computes it once instead of three times.', 'Liczy go raz zamiast trzy razy.'],
  ['FastRayTree', $G2, 'Search trees', 'Drzewa wyszukiwania', 'Builds them faster.', 'Szybciej je buduje.'],
  ['FastRayCacheList', $BOTH, 'List of traces', 'Lista promieni', 'Removes characters without a search.', 'Usuwa postacie bez szukania.'],
  ['FastZoneSort', $BOTH, 'Zones of sound and fog', 'Strefy dźwięku i mgły', 'Sorts them faster.', 'Szybciej je sortuje.'],
  ['FastVarReset', $BOTH, 'Script variables', 'Zmienne skryptów', 'Clears old references faster.', 'Szybciej czyści stare odwołania.'],
  ['FastNpcDelete', $G2, 'Remove characters', 'Usuwanie postaci', 'Does not load their models first.', 'Nie wczytuje najpierw ich modeli.'],
  ['FastListRemove', $BOTH, 'Items of new characters', 'Przedmioty nowych postaci', 'Fewer searches in long lists.', 'Mniej szukania w długich listach.'],
  ['FastRoutines', $BOTH, 'Daily routines', 'Plany dnia', 'Finds the routine of a character at once.', 'Od razu znajduje plan dnia postaci.'],
  ['FastAniSearch', $BOTH, 'Animations by name', 'Animacje po nazwie', 'Uses a table.', 'Korzysta z tabeli.'],
  ['FastAniInit', $G1, 'Names of animations', 'Nazwy animacji', 'Once for each kind of model.', 'Raz dla każdego modelu.'],
  ['FastWorldLists', $G1, 'New objects', 'Nowe obiekty', 'Finds their place at once.', 'Od razu znajduje ich miejsce.'],
  ['FastMeshLookup', $BOTH, 'Loaded meshes', 'Wczytane siatki', 'Finds meshes that are already there.', 'Znajduje siatki, które już są.'],
]],
[ 'Rest', 'SAVING AND PLAYING', 'ZAPIS I GRA', [
  ['FastBufferWrite', $BOTH, 'Write to memory', 'Zapis do pamięci', 'Saving: writes whole bytes.', 'Zapis: pisze całe bajty.'],
  ['FastFileWrite', $G1, 'Write in blocks', 'Zapis blokami', 'Saving: fewer, larger writes.', 'Zapis: rzadziej, ale więcej naraz.'],
  ['FastSaveCopy', $BOTH, 'No needless copies', 'Bez zbędnych kopii', 'Saving: copies fewer files.', 'Zapis: kopiuje mniej plików.'],
  ['FastFireSave', $BOTH, 'Fires stay lit', 'Ognie się palą', 'Saving: does not put out the fires.', 'Zapis: nie gasi ognisk.'],
  ['FastLogSave', $G2, 'Log of quests', 'Dziennik zadań', 'Saving: finds the entries faster.', 'Zapis: szybciej znajduje wpisy.'],
  ['FastHeap', $BOTH, 'Memory for small blocks', 'Pamięć na małe bloki', 'Faster memory for loads and saves.', 'Szybsza pamięć dla gry.'],
  ['FastProtect', $BOTH, 'Memory protection', 'Ochrona pamięci', 'Leaves out needless calls.', 'Pomija zbędne wywołania.'],
  ['FastNearestWaypoint', $BOTH, 'Nearest waypoint', 'Najbliższy punkt trasy', 'Also makes playing smoother.', 'Pomaga też w płynności gry.'],
  ['FastWaypoints', $G1, 'Waypoints by name', 'Punkty trasy po nazwie', 'Finds them in a table.', 'Szuka ich w tabeli.'],
  ['FastSymbolLookup', $BOTH, 'Script symbols', 'Symbole skryptów', 'Finds them by name faster.', 'Szybciej znajduje je po nazwie.'],
  ['FastClassLookup', $BOTH, 'Classes of objects', 'Klasy obiektów', 'Finds them by name faster.', 'Szybciej znajduje je po nazwie.'],
  ['FastNameCompare', $BOTH, 'Compare names', 'Porównywanie nazw', 'Faster comparison of names.', 'Szybciej porównuje nazwy.'],
  ['FastConcat', $BOTH, 'Put texts together', 'Łączenie tekstów', 'Asks for memory only once.', 'Prosi o pamięć tylko raz.'],
  ['FastUpper', $BOTH, 'Capital letters', 'Wielkie litery', 'Turns 16 letters at a time.', 'Zamienia 16 liter naraz.'],
  ['FastMonitorLookup', $BOTH, 'List of monitors', 'Lista monitorów', 'Asks Windows less often.', 'Rzadziej pyta o nie Windows.'],
]]);
my ($safe, $safePl) = (' Safe.', ' Bezpieczne.');
sub both { my ($en, $pl) = @_; return qq{Text("$en", "$pl")} }
for my $engine ([$G1, 'g1'], [$G2, 'g2a']) {
  my ($bit, $tag) = @$engine;
  my $out = <<'D';
META
{
  Parser = Menu;
  After = zUnionMenu.d;
  Namespace = zFastSaveLoad;
};

// Made by menu\menu.pl of zFastSaveLoad, so changes here get lost. https://github.com/Mimikkk/gothic-union-fastsave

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

// Other plugins of mimikkk only need an item with a name like this one: MenuItem_Mimikkk_...
instance MenuItem_Union_Auto_Mimikkk(C_MENU_ITEM_UNION_DEF)
{
  text[0]          = "mimikkk";
  text[1]          = "Fast Save";
  onselaction[0]   = SEL_ACTION_STARTMENU;
  onselaction_s[0] = "zFastSaveLoad:Menu_Mimikkk";
};

instance Menu_Mimikkk(C_PAGE)
{
  Menu_SearchItems("*MENUITEM_MIMIKKK_*");
};

instance MenuItem_Mimikkk_Title(C_TITLE)
{
  text[0] = "MIMIKKK";
};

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
D
  $out .= "  text[1]          = " . both('Faster loading and saving', 'Szybsze wczytywanie i zapisywanie') . ";\n  onselaction_s[0] = \"zFastSaveLoad:Menu_Main\";\n};\n";
  for my $page (@pages) {
    my ($name, $en, $pl, $rows) = @$page;
    $out .= "\ninstance Menu_$name(C_PAGE)\n{\n  Menu_SearchItems(\"ZFASTSAVELOAD:MENUITEM_\U$name\E_*\");\n};\n\ninstance MenuItem_${name}_Title(C_TITLE)\n{\n  text[0] = " . both($en, $pl) . ";\n};\n";
    my $n = 0;
    for my $r (@$rows) {
      my ($key, $engines, $nameEn, $namePl, $lineEn, $linePl, $en2, $pl2) = @$r;
      next unless $engines & $bit;
      if ($name ne 'Main') { $lineEn .= $safe; $linePl .= $safePl }
      for ($lineEn, $linePl) { die "too long for the line at the bottom: $_\n" if length > 52 }
      $out .= "\ninstance MenuItem_${name}_$key(C_NAME)\n{\n  Row     = $n;\n  posy    = Row_PY + Row_DY * Row;\n  text[0] = " . both($nameEn, $namePl) . ";\n  text[1] = " . both($lineEn, $linePl) . ";\n};\n";
      $out .= "\ninstance MenuItem_${name}_${key}_Value(C_VALUE)\n{\n  onchgsetoption = \"$key\";\n  text[0]        = " . both($en2 // $onoff[0], $pl2 // $onoff[1]) . ";\n};\n";
      $n++;
    }
    next if $name ne 'Main';
    for my $p (@pages[1 .. $#pages]) {
      $n++ if $p == $pages[1];
      $out .= "\ninstance MenuItem_Main_To$p->[0](C_LINK)\n{\n  Row              = $n;\n  posy             = Row_PY + Row_DY * Row;\n  text[0]          = " . both(ucfirst(lc $p->[1]) . ' ...', ucfirst(lc $p->[2]) . ' ...') . ";\n  text[1]          = " . both('Single speedups, to look for a problem.', 'Pojedyncze przyspieszenia, do szukania problemu.') . ";\n  onselaction_s[0] = \"zFastSaveLoad:Menu_$p->[0]\";\n};\n";
      $n++;
    }
  }
  open my $f, '>:raw:encoding(cp1250)', "menu/zFastSaveLoad-$tag.d" or die $!;
  print $f $out;
  close $f;
}
