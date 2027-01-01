## Using the gameflow

In OpenLara, the order for playing the levels for each TR version, was hardcoded in the engine, now it has a parser that can read a `.ini` file and you can set it as you want, by choosing the levels, the cutscenes, the ambient music, etc...

On the root of the project, on `bin/gameflow`, there are already the gameflow files preconfigured for each Tomb Raider version, including gold expansions

If you want to make one from scratch, here is an example and what does each function:

```ini
[game]
version = 1
start   = egypt
data_folder = 1
music_folder = 1
pix_folder = 1
fmv_folder = 1

[title]
file     = title
screen   = title
music    = 2

[level egypt]
id       = egypt
file     = egypt
music    = 59
sequence = play, stats

[cutscene larson]
id       = CUT1
file     = CUT1
music    = 23
sequence = play
```

The 1st block to type is `[game]`, that is the header of the gameflow
- version: indicates the version of the game (1-4)
- start: indicates the beginning level, by typing the id of the 1st level you want to use
- data/music/pix/fmv_folder: sets the folders where to take the data files (`data/<folder>/`), the audio tracks (`audio/<folder>/`), the loading screens (`pix/<folder>/`) and the videos (`fmv/<folder>/`), they can be one diferent between them

The 2nd block to type is `[title]`, used for the main title screen
- file: indicates the `.phd` file to use for the title
- screen: sets the picture to display in the title screen, a name without extension is searched in `pix_folder` (webp, png, pcx, bmp, raw, bin; webp only with the nix build)
- music: sets the music to play in the title screen

The 3rd block to type is `[level egypt]`, that indicates a level, with the name you want
- id: the id used for the gameflow
- file: indicates the `.phd` file to use for loading the level
- music: sets the music to play in the level
- sequence: sets the sequence of the level, see below

The 4th block, optional to use is `[custscene larson]` that indicates a custscene, with the name you want, the functionality is similar to the previous block.

#### Sequences
- play: indicates that the level is playable with Lara
- stats: displays the statistics when the level ends
- fmv: plays an fmv based on the file given by name: `fmv:VISION`
- cutscene: as fmv, but for the custscenes: `cutscene:larson`