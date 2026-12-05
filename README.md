# LOCUS-Converter

Standalone C++ desktop app and CLI for converting native osu!taiko maps to
[LOCUS](https://github.com/vaphe1ka/LOCUS) Song Sets. Use **Open** to load an OSU
or OSZ file, select its difficulties, set the generation parameters, then
choose **Generate**. In **Preview**, click a difficulty to see its route,
Difficulty and note density. **Play** and the timeline let you review the
route against the music. The checkboxes select difficulties for **Export pack**.
The save dialog suggests the song title (plus the difficulty when exporting
one chart), with Windows-safe filename characters. You can edit the name.
Import the resulting `.locuspack` from Song Setup in LOCUS.

For many songs, select multiple OSU/OSZ files in **Open**, drop several files,
or use **Batch** and **Add**. Set the shared parameters once, then **Batch export**
and choose an existing output directory. Each source produces its own pack
with all supported difficulties. The batch runs sequentially in the background,
continues after errors and shows per-source results; Cancel keeps completed packs.
Existing files are never replaced: duplicate names get numbered suffixes.
On Linux the destination filesystem must support hard links (e.g. ext4).
Windows uses a no-replace rename, including on FAT/exFAT.

## Build and run

On Windows, install CMake 3.25+, Visual Studio 2022 with Desktop development
with C++, and Git. Run `build_and_run.bat`. It pulls the current branch's
upstream with `git pull --ff-only` before building; dirty or diverged trees
stop the launcher. Set `LOCUS_SKIP_PULL=1` explicitly to build local changes
or a pinned checkout. To package a build, run
`cmake --install build/windows --config Release --prefix build/portable`.

For the portable CLI and tests:

```sh
cmake -S . -B build/core -DCMAKE_BUILD_TYPE=Release -DLOCUS_BUILD_TESTS=ON -DLOCUS_BUILD_BENCHMARKS=ON
cmake --build build/core --parallel 2
ctest --test-dir build/core --output-on-failure --no-tests=error
./build/core/locus-convert list path/to/source.osz
./build/core/locus-convert convert path/to/source.osz output.locuspack --difficulty 0
./build/core/locus-convert batch path/to/output first.osz second.osz --preset settings.json
./build/core/locus-converter-bench
```

Omit `--difficulty` to convert every supported difficulty; repeat the flag to
choose several indices. Pass `--preset settings.json` to use a preset saved
in the desktop app. The existing generator uses stable tie-breaking, so
identical input and parameters yield identical routes. New Song Set and
difficulty IDs are generated per run.

## Architecture and dependency updates

The source reader and CPU PCM decoder are optional LOCUS SDK targets. The
parser, audio features and generator live in `locus_generator`. Both desktop
and CLI use `locus_converter` for batch selection, presets and the existing
native pack codec. The desktop runs file reads, audio analysis, generation
and pack export on a worker and publishes completed results on the UI thread.

The SDK SHA is pinned in `cmake/locus_sdk.cmake`. For coordinated local work,
configure with `-DFETCHCONTENT_SOURCE_DIR_LOCUS_SDK=/absolute/path/to/LOCUS`.
Bump the pin only after running the converter tests and checking the output in
the game. Build-time downloads are cached by CMake. Conversion works offline.

- [Generator and parameter reference](docs/GENERATOR.md)
- [Converter roadmap](docs/ROADMAP.md)
- [Native package contract](https://github.com/vaphe1ka/LOCUS/blob/main/docs/SONG_SETS.md)

The desktop uses a pinned Noto Sans face (OFL-1.1), bundled next to the executable in `ui-fonts/`. Preview renders only the route ahead of the current marker, including when seeking or pausing.
