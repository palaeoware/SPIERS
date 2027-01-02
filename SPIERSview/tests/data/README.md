# SPIERSview test data

Files the SPIERSview tests (`SPIERSview/tests/viewcore`) open. The tests read them as they are: nothing
regenerates them during a test run, so every developer runs the same tests on the same bytes. The tests copy
a file to a temporary folder before opening it, since saving writes beside the file opened.

## spv/

Made by SPIERSedit's own SPV writer (`OutputModel` and `SliceComposer`, as File > Export to SPIERSview
writes), from small projects built in memory with masks and segments of known shapes:

| File | What it holds |
|------|---------------|
| `shapes.spv` | A 16 voxel cube and a sphere of radius 7.5, one mm a voxel |
| `groups.spv` | A group (two separate blobs, a closed hollow box at 50% fidelity), a merged group (rod and plate), a hidden object (not written) |
| `scaled.spv` | 10 pixels and 4 slices a mm, skew, uneven slice spacing, mirrored, XY downsampled by 2, part of the stack |
| `segments.spv` | Objects made by segments rather than masks, a switched off segment, Z downsampled by 2 |

`manifest.txt` lists each file with the voxel count of each object written; the shapes, settings and objects
are in `SPIERSedit/tests/spvfixtures/spvfixturesmain.cpp`.

To add a fixture, or when SPIERSedit's SPV output changes on purpose, build and run the generator (Windows,
Git Bash, from the repository root):

```bash
Q="$(cygpath -w "$PWD/SPIERSedit/tests/scripts/qtenv.bat")"; PRO="$(cygpath -w "$PWD/SPIERSedit/tests/spvfixtures/spvfixtures.pro")"
mkdir -p ~/spiers-build/spvfixtures && cd ~/spiers-build/spvfixtures
cmd //c "$Q" qmake "$PRO" && cmd //c "$Q" spiersmake 8 && PATH="$(cygpath -u "$QTDIR")/bin:$PATH" bin/make_spv_fixtures.exe
```

It writes into this folder (or the folder given as its argument). Run it twice: the files must come out the
same. A changed fixture changes SPIERSview's golden files: update them in the same commit, and say why.

## old/

Two files from before the tests existed, kept because they cover formats the fixtures above do not:

| File | Format |
|------|--------|
| `Cube_100x100x100px_1pxTo1mm.spv` | Version 1000: SPIERSedit's legacy exporter (read by `SPVReader::version5Below()`) |
| `Sphere_100x100x100px_1pxTo1mm.spv` | Version 10: saved by SPIERSview |

## vaxml/

| Folder | What it holds |
|--------|---------------|
| `groups/` | A VAXML file and its STL files, exported by SPIERSview from `spv/groups.spv` |
| `url/` | Hand-made: one object whose STL file is missing and which names a `<url>` (`http://127.0.0.1:9/`, where nothing listens, so no network is used) |
| `outside/` | Hand-made: one object whose file name, `../outside.stl`, leads outside the VAXML file's folder |
