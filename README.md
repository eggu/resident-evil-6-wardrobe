# RE6 Wardrobe

Pick the costume each character wears in the Resident Evil 6 (PC Steam) campaigns, including the extra costumes, switch costume mods per costume and recolor the parts of a costume from an in-game panel, without overwriting the game's files.

## Install

Works with game version 1.0.6 or 1.1.0.

The game folder needs an ASI Loader (`dinput8.dll`). If another `.asi` mod already works in your game, you have one. Otherwise download `Ultimate-ASI-Loader.zip` (the 32-bit one, not `_x64`) from https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases and copy its `dinput8.dll` next to `BH6.exe`.

1. Exit the game.
2. In your Steam library, right-click Resident Evil 6 and choose **Manage → Browse local files**.
3. Copy `RE6.Wardrobe.asi`, `RE6.Wardrobe.ini` and the `Wardrobe` folder into that folder (next to `BH6.exe`). The `Wardrobe` folder holds the part and stocking data and sample presets; if you already have one, let the copy merge into it.
4. Start the game.

**Updating:** copy the new files the same way, except `RE6.Wardrobe.ini`: it holds your settings, chosen mods and colors, so keep the one you have. Your mods and saved presets in the `Wardrobe` folder stay.

**RE6.Wardrobe.NoStockings** is the same mod without the stockings (a much smaller download). Install it instead of the main file, the same way; the **Stockings** column then has nothing to put on, and outfit mods that come with stockings are worn with bare legs.

## Usage

Press **F8** in game to open and close the panel. While the mouse is over the panel or the panel is selected, the keyboard and mouse go to the panel only, not to the game or other mods. Click outside the panel to give them back to the game. Changes are saved at once.

- **Wardrobe**: choose a character with the buttons at the top; **Wetness** under them sets how wet the clothes and skin look (see below). The table lists the character's costumes and what is chosen for each; what the game has by itself is dimmed. Click a cell to change it below the table; **Reset** there takes that choice back (for a preset, choose *(none)*). Drag the panel's edge to make it larger: long lists show more rows.
  - **Preset**: saved looks of the costume, each with every choice in the row (see below).
  - **Mod, outfit**: under **Costume mods**, a mod for that costume, *original*, or a mod made for another costume, worn as an outfit. **Shuffle at every load** wears another of the ticked costume mods and game costumes at every load. **Rescan** reads `Wardrobe\_mods` again. Each mod keeps its own Parts and Tints. Under **Game costumes**, another costume of the game worn by this one (see below). **Wear** sets how torn and dirty the game's own costume is (see below).
  - **Shape**: bust, waist, hips, thighs and calves of Helena, Sherry and Ada (see below).
  - **Parts**: recolor the costume's **Parts**, or repaint its textures under **Tints** (see below).
  - **Stockings**: stockings on the bare legs of some costumes (see below).
- **Campaigns & figures**: the costume each character wears in the campaigns and their cutscenes: click it under **Wears** and choose another below the table. *game default* keeps the costume the chapter normally uses. The extra costumes are listed as *Extra 1–3*. The costume shows from the next chapter, checkpoint or continue, and applies to the partner too. Helena wears it in Leon 2-6 too, with Deborah on her back; untick **Helena keeps her outfit while carrying Deborah** for the game's costume there. Under **Figures**, choose the character and the costume each figure of the figure viewer (Special Features) shows, with its mod and look. **Dressed now** shows the preset or the mod of that costume; click it to open the costume in the Wardrobe tab. A figure open in the viewer loads again by itself to show the change, also after a change of its outfit, shape, Wear or mod. A costume a figure cannot wear is grayed out. Both need the Ultimate Shader Pack (see below); until it is installed the choices are grayed out. While a figure is open, the top of the panel has an **Edit** button for each costume it shows (opens it in the Wardrobe tab), **Auto-rotate** (untick it to keep the figure as you turned it) and **Cloth sways** (untick it to have an outfit's cloth hang still as the figure turns). They are under **Figures** too, with how fast a figure turns (**Rotation speed**) and how long after you last turned it it starts (**Starts after**, 0–60 seconds). With a figure open in the viewer, **-** and **=** put on the previous and the next mod in the **Costume mods** list of the costume it shows, also with the panel closed; the name of the mod shows for a moment. A game costume worn as an outfit, or the shuffle, is taken off by it. The keys are changed in **Settings**.
- **Settings**: the panel **Language** (English, 한국어, or the Windows language: the default), the **Shortcuts** (press **Change**, then the new key; **Turn off** for the two mod keys), the cache size and **Clear cache**, how cutscenes draw a part they have no shader for (see *Story costumes: Ultimate Shader Pack*), and whether the Ultimate Shader Pack and your costume mods are found (**Check mods and shaders again** after adding files).

## Story costumes: Ultimate Shader Pack

Each chapter ships only the shaders of its own costumes, so a costume from another chapter draws black or with missing parts. Costumes from other chapters therefore need the **Ultimate Shader Pack**, which holds the shaders of every costume.

1. Download **Model Swap Patch + Ultimate Shader Pack Combined** from https://www.nexusmods.com/residentevil6/mods/730 (Files tab, about 1 GB).
2. Install it as its page says: put the downloaded file in the Resident Evil 6 mods folder of **Fluffy Mod Manager** and enable it there. Without Fluffy Mod Manager, extract the zip and copy its `nativePC` folder into the game folder, replacing the files when asked (back up the game folder first, or use Steam's **Verify integrity of game files** to undo it).
3. Start the game, press **F8** and open **Campaigns & figures**. The costumes become available; if the game was already running, press **Check again**. **Hide** puts the notice about the missing pack away; **Settings → Installed** shows it again.

In cutscenes, a costume from another chapter can look a little off in some shots: a part may be lit differently from the rest, or look flat. The cutscene has no shader for that costume, so RE6 Wardrobe uses the closest one it has. During gameplay the costume shows normally. **Tone down surfaces without a shader** under **Settings → Cutscenes** keeps such parts from glowing (on by default), and **Brightness** sets how bright they are.

In cutscenes, a costume mod's own cutscene head is shown if the mod has one; otherwise the game's own head is shown.

## Adding costume mods

1. Start the game once with RE6 Wardrobe installed. This creates the folder `Wardrobe\_mods` in the game folder.
2. Extract the downloaded costume mod (right-click → Extract All, or 7-Zip). Mods still in a `.zip`, `.7z` or `.rar` file are not read.
3. Move the extracted folder into `Wardrobe\_mods` as it is, for example `Wardrobe\_mods\Red Jacket Leon\…`. Do not copy its files into `nativePC`, even if the mod's readme says so.
4. In the game, press **F8**, open **Wardrobe**, choose the character, click **Mod, outfit** in the row of the costume the mod changes, press **Rescan** and pick the mod under **Costume mods**. A mod with several option folders lists each option, under the option's name when the mod was made for Fluffy Mod Manager.
5. A mod that changes only textures shows at once; other mods show the next time the game loads that costume.

**Shuffle at every load** under **Mod, outfit** wears another of *original*, the **Costume mods** and the **Game costumes** listed for the costume each time the game loads it. While it is on, a box before each entry in both lists says whether the shuffle draws it: untick one to leave it out, or use **Tick all** and **Untick all** for the list shown. The table shows what the next load wears. Rest the mouse on a mod for its author, version and description, and what it comes with (stockings, body shape, colors).

Each mod (and *original*) has its own Parts and Tint: switching mods switches to that mod's colors, and a shuffled costume wears the drawn mod's. A costume preset keeps the mod chosen with it.

Only player costume files (`uPl…arc`) are read. A mod that changes many costumes at once (a game-wide texture pack) is left out; install it and other mods (sounds, tools) as their own readme says.

## Wearing another character's costume

Helena, Sherry and Ada can wear some of each other's costumes: the character keeps her own face, hair, hands and voice and wears the other costume's clothes. Every playable character can also wear any of their own other costumes. Not every pair fits: Helena's Usa and Asia clothes on her Extra 1 and 2, and the other way round, leave a gap at the neck.

1. Press **F8**, open **Wardrobe**, choose the character and click **Mod, outfit** in the row of the costume she should change, for example *Sherry, Extra 1*.
2. Under **Game costumes**, choose the costume to wear, for example *Ada Extra 1 (Omake00)*. *own clothes* goes back to her own.
3. It shows the next time the game loads that costume (checkpoint, continue or chapter).

| Character (costume) | Can wear |
|---|---|
| Helena (Usa, Asia) | Sherry Monitor, Sherry Asia, Sherry Extra 1–2, Ada A, Ada Carla, Ada Extra 1–2 |
| Helena (Extra 1, Extra 2) | Sherry Asia, Sherry Extra 1–2, Ada A, Ada Carla, Ada Extra 1–2 |
| Sherry (Europe, Monitor, Asia, Snow) | Ada A, Ada Carla |
| Sherry (Extra 1, Extra 2) | Ada A, Ada Carla, Ada Extra 1–2 |
| Ada (A, Carla, Extra 1, Extra 2) | Helena Asia, Sherry Monitor, Sherry Asia, Sherry Extra 1–2 |

A costume mod installed for one costume can be worn by the same character's other costumes too: under **Costume mods**, after the costume's own, it is listed by its mod name. A mod made for several costumes is listed once for each, with the costume, for example *Resident Evil Requiem - Sherry Birkin (Sherry Europe)*. A mod that dresses several costumes in the same clothes then needs only one of them chosen, and the others keep their own. Parts, Tints and Stockings do not apply to a mod's clothes.

The body shape (figure) comes with the clothes. For Helena, Sherry and Ada, **Shape** holds **Bust**, **Waist**, **Hips**, **Thighs** and **Calves** (bust 50–180 %, waist and hips 50–200 %, thighs and calves 50–160 %) which reshape the body worn together with its clothes: the costume's own, an outfit's or a costume mod's (with the mods shuffled, each mod drawn). The change shows on the costume worn soon after you let go of the slider; with the mods shuffled, or right after choosing another outfit, it shows the next time the game loads the costume. **Reset** sets every value back to 100 %. Far from 100 %, a skirt or long hair can pass through the body when it moves. An outfit replaces the clothes of a costume mod chosen for the same costume; Parts and Tint still apply. In the campaigns, choose the costume under **Campaigns & figures** as usual (needs the Ultimate Shader Pack).

## Wear

In the campaigns the story costumes get torn and dirty as the chapters go on. **Wear** keeps one state in every chapter:

1. Press **F8**, open **Wardrobe**, choose the character and click **Mod, outfit** in the row of a story costume, for example *Helena, Usa*.
2. Under **Wear**, choose *clean* (as in the first chapter) or *damage 1*, *damage 2*, … (more torn and dirty). *game* goes back to the story's own.
3. It shows the next time the game loads the costume (checkpoint, continue or chapter).

Wear is for the game's own costume: with a costume mod or an outfit chosen for that costume it cannot be set. It needs the Ultimate Shader Pack (see *Story costumes: Ultimate Shader Pack*). Parts, Tint and Stockings still apply.

## Wet clothes

Leon's chapter 2 starts with wet clothes. There and in a few other chapters, clothes also get wet in water and dry by themselves. Costume mods get wet there too, with nothing to set up, even those that were not made for it. In the chapters where the characters' face and skin shine from sweat or rain, they shine with costume mods too.

**Wetness** makes a character look wet anywhere:

1. Press **F8**, open **Wardrobe** and choose the character.
2. Move **Wetness** between 0 and 100 %. It shows at once in play, in cutscenes and in the figure viewer; with the game paused, when it goes on.

Each character has one Wetness for all costumes; costume presets do not hold it. A costume mod can bring a Wetness of its own: the slider then says *this mod's own*, and what you change counts for that mod only. At 0 % the clothes get wet only where the game wets them.

To have costume mods stay dry there too, untick **Costume mods get wet by themselves** in **Settings**. The Wetness slider still works.

## Recoloring parts

1. Press **F8**, open **Wardrobe**, choose the character and click **Parts** in the costume's row.
2. Each part (trousers, gun, holster, hair, …) has a switch, a color and an opacity. Tick the switch and pick a color; at 0% opacity the part keeps its own colors. Parts of a kind (clothes, headwear, shoes and gloves, …) are listed under a heading that folds. Some parts have **Hide**, which takes them off the model: for example Sherry's *Monitor* top (to show a bodystocking), scarves, holsters, weapons, Ada's *Carla* overskirt, and what the *Extra* costumes have on the head (Ada's flower, Helena's cap, Sherry's headband, Jake's sunglasses, Leon's eye patch).
3. A row with an arrow is a group (for example *holster*): its switch, color or opacity goes to every part in it, and a part you set yourself keeps its own. The *skin* group is shown only while the costume is the game's own (no mod selected).
4. Right-click a part's name to reset it; **Reset** resets all of them. To have a part of a costume mod hidden from the start on every costume that wears it, exit the game, open `parts.ini` in the mod's folder in `Wardrobe\_mods` with Notepad and add the line `Hidden=1` under the part's name in brackets, for example `[roses]`. This works for parts that have **Hide**; a part you changed before keeps your choice until you reset it.
5. **Tints** changes any texture of the costume: choose the texture (it blinks on the character for a few seconds so you can see where it is), then a mode. *tint* multiplies it by a color filter with a brightness (white at 1x keeps the original colors); *repaint* paints it in the color, white included, keeping its shading. Both have an opacity. **Reset** removes it.
6. Changes show at once on the costume a character wears now and are kept for later loads. A story costume change shows when the game next loads the costume (checkpoint, continue or chapter).

**Preset** keeps looks of a costume with every choice made for it: the mod or outfit with its body shape, Wear, Parts, Tints and Stockings. *(none)* puts the costume back as it comes. Type a name and press **Save as**; choose one from the list to put it on, **Save** to keep changes in it, **Random** for another one, **Delete** to remove it. **Shuffle at every load** puts on another preset every time the game loads the costume; while it is ticked, untick a preset in the list to leave it out. **Export** copies the selected preset to the clipboard and **Import** adds one from the clipboard (choose the same character first). A character's costumes share their presets: those saved on another costume are listed with its name, for example *Royal blue silk (A)*, and put that costume's clothes or mod on the one you wear; **Save** and **Delete** change the shared preset, and the shuffle draws from all of them unless you untick some. A choice the costume can no longer take (a mod that is not installed) is left as it is, and the panel says so. Ada's, Helena's and Sherry's costumes come with sample presets (colors, and stockings or a bodystocking where the costume can wear them, on the costume's own clothes without a mod or outfit); **Save** keeps a changed copy as your own. Samples can be deleted too and stay away after an update; **Restore samples** brings them back.

Parts are recolored in copies of the costume's files, kept in `Wardrobe\_cache` (up to 2048 MB, set in **Settings**). A copy holds only what is new; the rest is read from the game's and the mod's own files. Of each file, the copy in use and the one before it are kept; older ones are deleted about two minutes after your last change. **Clear cache** in **Settings** deletes the copies no choice needs now; just used ones go about two minutes later. The files of every costume with an outfit, colors, stockings or a body shape stay, worn or not, even over the limit: to free them, take the choice off costumes you do not wear. If a costume mod is selected, its files are recolored.

## Defaults of a costume mod

A costume mod can say how it looks until the player changes something. Exit the game, open `modinfo.ini` in the mod's folder in `Wardrobe\_mods` with Notepad (make the file if there is none) and add the lines you want:

| Line | What it sets |
|---|---|
| `Wetness=40` | **Wetness**, 0 to 100 |
| `Figure=110,95,105,110,100` | **Body shape**: bust, waist, hips, thighs and calves in % |
| `Part.<part name>=on 200,30,30 80` | a part's switch, color (red, green, blue) and opacity; `hide` at the end hides it. For mods with a `parts.ini` |
| `Tint.<texture>=…` | a texture's **Tint** |
| `Stocking=…` | the stockings put on when the mod is chosen |
| `Hair=27,28,34` | the hair color |

The easiest way to get them: set the look in the panel, save it as a costume preset, and copy its `Figure=`, `Part.…=`, `Tint.…=` and `Stocking=` lines from `Wardrobe\_presets\<character>\<costume>.ini`. What a player sets in the panel comes before these lines, and **Reset** goes back to them.

## Stockings

These costumes can wear stockings: Sherry's *Monitor*, *Extra 1* and *Extra 2*, Ada's *Extra 1*, *Extra 2* and *Carla*, and Helena's *Extra 1* and *Extra 2*. In **Wardrobe**, click **Stockings** in the row of one of them (with *original* as its mod). **Wear** puts them on or takes them off. The buttons under it open one group at a time:

- **Fabric**: *plain*, or a fabric such as sheer, semi-opaque, opaque, satin, latex, leather or rib knit. Choosing one sets its usual denier, stretch and gloss. **Color** is the fabric's.
- **Denier**: how sheer they are: 10–20 shows the skin, 40 is semi-opaque, 80 and over is opaque.
- **Stretch**: how much sheerer they are where the body is wide: the hips most, then the thighs, the knees and the calves, with the feet and ankles a little denser. The body part of a bodystocking stretches 70% as much as the legs, or as set under **Body look**. Each fabric starts at its own value: loose ones such as sheer high, leather close to 0%, *plain* at 100%. 0% is the same all over, and over 100% exaggerates it. A larger waist, hip, thigh or calf under **Shape** stretches them more.
- **Gloss**: how much they shine, from 0 (matte) to 2.
- **Pattern**: fishnet, lace, dots, stripes, butterflies, thorn vines, skulls, a corset lacing and more. **Pattern size** makes it larger or smaller, **Pattern angle** turns it, **Pattern strength** makes it fainter or bolder, **Pattern depth** sets how far it stands out (0%: flat; nets, lace and seams start at 100%, printed patterns at 50%).
- **Length**: *Tights* cover the whole leg and may have a **Band**: a control top, a girdle line or a crotchless top. *Thigh-high* ends at a **Band** on the thigh: *plain*, lace, satin, or a garter with straps and clasps. **Top** sets its height.
- **Body** (Sherry's *Monitor*, *Extra 1* and *Extra 2*, Ada's three): a stocking over the body too, *Sleeveless* or *With sleeves* (**Armhole**, **Sleeve length**), with a **Neckline**: crew, round, V neck, halter, camisole or tube top. **Edge band** sets the width of the band along its edges (0: none), **Edge density** how opaque it is. **Body look** gives it a fabric, stretch and colors of its own.
- **Hands** (the same costumes): *Gloves*, with a **Glove length** up the arm and a **Glove look** of their own.
- **Band details**: the band's sizes (height, strap width, clasp size and so on), and **Band colors** for the band, the straps and the clasps or bows.
- **Pattern color**: tick to give the pattern and the band's trim a color of their own; otherwise they take the fabric's.

**Random** puts on a random pair; **Reset** takes them off and clears the settings. Changes wait for **Apply** (**Undo** drops them); applied stockings show like Parts changes, and costume presets keep them. **Presets** here keep stockings alone and are shared by every character, costume and outfit: **Save as** stores the stockings as set, and choosing one puts it on right away; **Apply** is only for settings you change yourself. **Shuffle at every load** wears another stocking preset every time the game loads this costume; while it is ticked, untick a preset in the list to leave it out. It ends when you choose a preset or apply stockings of your own. With the costume presets shuffled too, the stockings are drawn separately. A few sample stocking presets come with Wardrobe; they can be deleted and restored the same way. Settings for a bodystocking are left out on legs that cannot wear one.

Your own fabrics and patterns, and stockings for other costumes, can be added with the stocking kit: [docs/stocking-kit.en.md](docs/stocking-kit.en.md).

## Uninstall

Exit the game and delete `RE6.Wardrobe.asi`, `RE6.Wardrobe.ini` and `RE6.Wardrobe.log`. Delete the `Wardrobe` folder too unless you want to keep your mods and presets.

## Build

Requires Python 3 and i686-w64-mingw32 GCC/G++. Dear ImGui and MinHook sources are included.

```sh
python3 build.py
```

The result is written to `dist/`, with the part data from `data/Wardrobe`. See `THIRD_PARTY_LICENSES.txt` for licenses.

The part data is made from the game's own models (after `python3 build.py`, with numpy, pillow and scipy):

```sh
python3 tools/re6_parts.py build "<game folder>/nativePC/arc/DX9" data/Wardrobe/_parts
```
