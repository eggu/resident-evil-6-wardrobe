# RE6 Wardrobe Stocking Kit

The stocking kit adds your own content to RE6 Wardrobe's stockings:

- **Fabrics**: an all-over fabric such as a knit or a satin. Fabrics appear in the panel's **Fabric** list.
- **Patterns**: a motif laid over the fabric, such as lace or stars. Patterns appear in the **Pattern** list.
- **Costumes**: stocking data for a costume that has none yet, so that its **Stockings** section appears.

The kit runs on your PC and writes into the game folder's `Wardrobe` folder. The game side needs nothing beyond RE6 Wardrobe.

## Requirements

- [Python](https://www.python.org/downloads/) 3.11 or later and [uv](https://docs.astral.sh/uv/getting-started/installation/)
- The RE6 Wardrobe source folder. The kit is `tools\re6_stocking_kit.py` in it.
- For costumes only: a C++ compiler available as `c++` (for example g++ from [MSYS2](https://www.msys2.org/)). Build the helper once in the source folder with `c++ -std=c++17 -O2 tools/parts_host.cpp -o build/parts_host`.

Open a terminal in the source folder. Every command in this guide starts like this:

```
uv run -q --with numpy,pillow,scipy python tools/re6_stocking_kit.py
```

This guide writes that as `kit`. The first run downloads the Python packages and can take a minute.

## Maps

A fabric or pattern consists of three 8-bit grayscale PNG files with these names, in one folder:

| File | Black | White |
|---|---|---|
| `opacity.png` | open: the skin shows | dense: the fabric covers the skin |
| `height.png` | lowest | highest (raised yarn, embroidery) |
| `gloss.png` | matte | shiny |

Mid-gray opacity is a sheer fabric. Do not bake lighting or shadows into the maps; the game lights them.

- **Square, same size**: all three maps have the same size, a power of two from 256 to 4096. 1024 × 1024 is recommended.
- **Grayscale**: an RGB file is accepted only if every pixel is gray.
- **Tileable**: the tile repeats around and along the leg. The first and last rows must be equal, and so must the first and last columns. The kit warns when they differ, because the seams would show.

### Repeat

`--repeat AROUND HEIGHT` sets how the tile is laid on the leg:

- `AROUND`: the number of tiles around the leg. It must be a whole number, or the pattern breaks at the back of the leg.
- `HEIGHT`: the length of one tile along the leg, in model units (about centimeters).

The default is `6 6`. For larger motifs, use fewer tiles around and a longer height, such as `4 9` or `3 12`.

Other options:

- `--relief`: height of the surface relief. The default is 0.02; use 0.03 to 0.10 for raised embroidery or thick yarn.
- `--denier`, `--gloss` (fabrics only): the denier and gloss the panel starts from. The defaults are 20 and 1.0.

## Adding a fabric or a pattern

1. Exit the game.
2. Put `opacity.png`, `height.png` and `gloss.png` in a folder, for example `C:\maps\my-silk`.
3. Run, with `--lib` set to the game folder's `Wardrobe\_stockings_lib`:

   ```
   kit add-base "my silk" --maps C:\maps\my-silk --denier 30 --gloss 1.5 --lib "C:\...\Resident Evil 6\Wardrobe\_stockings_lib"
   kit add-pattern "my roses" --maps C:\maps\my-roses --repeat 3 12 --relief 0.03 --lib "C:\...\Resident Evil 6\Wardrobe\_stockings_lib"
   ```

   The name is what the panel shows. It can contain letters, digits, spaces, `-` and `_`, and cannot be a built-in name. Adding the same name again replaces it.
4. Start the game. The new entry appears in the panel's list.

A pattern draws only its motif over the fabric: the lowest opacity in `opacity.png` is taken as the background and removed, so the motif's background can be black or a uniform gray.

`kit remove "my silk" --lib ...` takes one of yours out again. When you update RE6 Wardrobe, its update replaces `_stockings_lib`; run your `add-base` and `add-pattern` commands once more afterwards.

## Adding a costume

1. List the costume's skin maps and garments:

   ```
   kit inspect Ada Omake00 --game "C:\...\Resident Evil 6"
   ```

   Character and costume names are those of the Wardrobe tab (`Omake00` is Extra 1). The kit lists each skin map with the heights its models draw on it (feet at 0), and each garment with its lowest height.
2. Write the data:

   ```
   kit add-costume Ada Omake00 --texture data\chara\pl\pl0600\model\pl0690_16_arm_BM --hem 92 --below 98 --game "C:\...\Resident Evil 6" --out "C:\...\Resident Evil 6\Wardrobe\_parts"
   ```

   - `--texture`: the skin map that holds the legs, as `inspect` lists it.
   - `--hem`: the lowest garment edge above the legs. A thigh-high's top starts a little under it.
   - `--below`: needed when the map also holds the arms or the torso. The legs are the part below this height (the hips).

   When the map holds the feet, the panel offers **Feet: Footless**. Where the legs meet on the map, a crotchless band's openings work too.
3. Start the game and choose the costume. Put on stockings with the pattern *hoop stripe*, then *back seam*. Check that only the legs are striped, that the stripes run level, and that the seam runs down the middle of the back.

Limits: the data is for the original costume; a costume mod keeps its own legs. A costume whose shoes have high heels may need `--ankle-from` (see `kit add-costume -h`).
