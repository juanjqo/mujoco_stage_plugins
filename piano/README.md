# Piano

A piano with keys that move, and a plugin that gives it sound: a key that goes down plays its note, whatever pushes it. It can also play a
song on its own, as a player piano, with its notes falling on the keys.

![The piano on a table plays a song. Its notes are bars of colors that fall on the keys, and the keys that are down have the same colors](piano.jpg)

[Build the plugins](../README.md#build), and listen to it:

```bash
./build/piano/piano_demo
./build/piano/piano_demo rondo_alla_turca
```

## Play it

**In the editor**: open `piano/piano.xml`, or add it to a scene, and load `build/piano/libpiano.so` with **Plugins > Load plugin...** Start the
simulation (Space), and click the keys. Or choose a song in the **Plugins** panel.

**With a robot**: there is nothing to connect. A key needs 0.3 N at its front to start moving, and 0.55 N to reach the bottom, 10 mm below. As in a
real piano, the faster it goes down, the louder it sounds.

**In your program**:

```cpp
scene.add_model_from_file("piano/piano.xml", "piano_", 1 + 0.5*E_*(0.7*k_));
sim.load_model(scene.build());
sim.load_plugin("piano", "build/piano/libpiano.so");
sim.set_plugin_setting("piano", "song", std::string("ode_to_joy"));
```

| Setting | What it is |
|---|---|
| `volume` | From 0 to 1 |
| `instrument` | `piano`, `music_box` or `organ` |
| `pedal` | The notes go on when their keys go up |
| `bars` | The notes of the song fall on the keys, and each one touches its key when it sounds. The longer the bar, the longer the note |
| `colors` | The keys that are down have the color of who plays them: orange for the melody, green for the chords, blue for the bass, and purple for a click, a hand or a robot |
| `click` | A click on a key plays it, instead of selecting it. Without it, select a key and drag it down with Ctrl and the left button |
| `song` | `none`, `ode_to_joy` or `rondo_alla_turca`. The plugin pushes the keys, so they move as if somebody played |
| `speed` | Of the song: 1 is its own one, with which *Ode to Joy* takes 1 min 40 s, and the *Rondo*, 3 min 23 s |

## The model

[piano.xml](piano.xml) does not need the plugin: it opens in any program with MuJoCo, without sound. It has 88 keys, from A0 to C8, and a script writes it.
For a smaller one, e.g., with two octaves:

```bash
python3 piano/make_piano.py --first 48 --keys 25
```

The songs then lose the notes that it does not have.

The plugin works with any model that has joints named `key_<MIDI number>`, also with a prefix, that go from 0 to 0.05 rad. For the songs, their bodies must
have the same name, and turn about their x axis. `key_60` is the middle C.

## How it works

The [tutorial](../sound/README.md) explains the parts that are the same as in the plugin of sound. The rest, in [piano.cpp](piano.cpp):

- **Before each step**, it reads the angles of the keys. A note starts at 0.03 rad and ends at 0.02 rad. With only one limit, a key that trembles there would
  play many times.
- **Each note** is the sum of some sines, whose frequencies and durations make it sound as one instrument or another. There are no recordings of a piano, so
  it sounds as a simple one.
- **A song** is a list of notes, each with its key, its time and its strength. The plugin pushes the keys with `set_external_wrench()`, and the rest is the
  same as if a finger did it.

- **The bars and the colors** are zones of mujoco_stage, which are only drawn. All the bars hang from one reference frame, so only that one moves. See
  [drawing.h](drawing.h). In the editor, the **Visualization** panel lists them while they fall.

## The songs

They are in [songs.h](songs.h):

- *Ode to Joy*, by Beethoven, is an arrangement for this piano, of 788 notes: the theme alone in the low keys, then over broken chords, and then in octaves with
  full chords.
- *Rondo alla Turca*, by Mozart, has the 2830 notes of the score, with its repetitions. [make_rondo.py](make_rondo.py) took them from that of the
  [Mutopia project](https://www.mutopiaproject.org), which Rune Zedeler and Chris Sawer typeset and put in the public domain.

Cappy says the title and the author of a song when it starts, and they stay in the **Messages** panel.

To add another song, write a function that returns its notes, and add its name in `songs()` and in the choices of the setting `song`.

A replay of a recording is silent, since `before_step()` is not called, but it has the bars and the colors.
