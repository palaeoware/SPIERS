.. _datasetcheck:

Dataset Check
=============

A SPIERSedit dataset is made of many files: the source images, and for
every slice a masks file, a locks file and one image for each segment.
SPIERSedit normally reads these one slice at a time, as you move through
the dataset, so a problem in one of them only shows when you reach that
slice. Some problems do not show at all. The most important of these is a
masks file that holds mask numbers the project does not have, for
example because masks files were copied in from another project, because
the *.spe* file was put back from an older copy, or because SPIERSedit
stopped before the project was saved. SPIERSedit shows such pixels as
mask 0 and, as soon as that slice is changed, saves them as mask 0, so
the information is lost without any warning.

The dataset check looks through every file of a project once, finds
these problems, and lets you decide what to do about each. The result is
saved in the project's *.spe* file, so a project is checked only once.

What is checked
---------------

The dataset check is made up of four checks:

- **Mask numbers the project does not have**: every masks file is read
  for mask numbers higher than the project's masks.
- **Masks and locks files the right size**: every masks and locks file
  must hold exactly one slice's worth of pixels and decompress correctly.
- **Segment images the right size and format**: every segment image must
  be a greyscale image of the slices' size. Only the start of each file
  (its header) is read, so a file cut short after a good header is not
  found.
- **Source images present and readable**: every source image must exist
  and be an image of the slices' size. As for segment images, only the
  header is read. SPIERSedit cannot repair source images, so problems
  with them are listed but not fixed.

Each check has a version number. When a later version of SPIERSedit
improves a check, its version number goes up, and projects checked with
the older version are offered the check again.

When it runs
------------

The check is offered when a project is opened (*File > Open*, *Open
Recent*, *More*, or a *.spe* file opened from outside SPIERSedit) or
imported (*File > Import*) and any of the four checks has not yet passed
in its current version. It is offered *before* the project that is open
now is closed, so you can still change your mind and keep working on the
open project.

Projects made with *File > New* are recorded as having passed every
check, because SPIERSedit wrote every one of their working files itself.

The check can be run again at any time on the open project with *File >
Check dataset files...* (see below).

Step 1: the question
--------------------

.. figure:: _static/figure_DCHK1.png
    :align: center
    :width: 80%

    Figure DCHK1. The question shown when a project whose files have not
    been checked is opened.

The question (Figure DCHK1) lists the checks that are due and why: never
run, updated since it ran, or found problems that were left as they were.
It also gives the number of slices, their size in pixels and an estimate
of how long the check will take. The check reads the files on several
processor cores at once; a dataset of a few hundred slices usually takes
seconds, and a large dataset (thousands of slices of several thousand
pixels square) a minute or more.

There are three choices:

- **Check now** runs the check (Step 2).
- **Open without checking** (the default, chosen by pressing *Enter*)
  opens the project as SPIERSedit always has: nothing is checked, nothing
  is recorded, and unknown mask numbers are shown as mask 0. The question
  is asked again the next time the project is opened.
- **Stop** (or *Escape*) does not open the project. The project that was
  open stays open, and nothing on disk changes. When importing, the copy
  of the dataset that *File > Import* made is removed.

If the project's working folder (which holds every masks, locks and
segment file) is missing, a warning is shown instead of the question,
because every file in it would read as missing. It offers *Open anyway*
or *Stop*. If the folder was moved or renamed, choose *Stop*, put it back
beside the *.spe* file, and open the project again.

Step 2: the check
-----------------

A progress bar shows the check working through the slices. Pressing
*Escape* or closing the progress window stops the check and counts as
*Stop*: the project is not opened and nothing changes.

If nothing is found, the project opens at once, and the checks are
recorded as passed in its *.spe* file. You will not be asked again.

Step 3: the report
------------------

.. figure:: _static/figure_DCHK2.png
    :align: center
    :width: 95%

    Figure DCHK2. The report of a check that found mask numbers the
    project does not have, a masks file that cannot be read, and a segment
    image of the wrong size.

If the check finds anything, a report lists it (Figure DCHK2), in a
section for each kind of problem. Only sections with problems are shown.
Each section that can be fixed has a tick box: ticked, the problem is
fixed; unticked, it is left as it is. Every box starts ticked.

**Mask numbers the project does not have.** The table has a row for
each unknown mask number, with the number of slices and pixels that hold
it. *Write as* chooses what that number becomes in the masks files:

- *New mask* (the default) adds a new mask to the project and writes the
  pixels as that mask, so nothing is lost. New masks are numbered on from
  the project's last mask, in the order of the table, and are named after
  the number they had in the files (*Unknown mask 7*, for example), so
  they are easy to find in the :ref:`Masks panel <masks>` and rename or
  recolour afterwards.
- One of the project's existing masks joins the pixels to that mask. Use
  this when you know which mask the pixels belong to, for example when
  masks files were copied in from a project with the same masks.
- Mask 0 (the background) writes the pixels as background. This is what
  SPIERSedit does anyway when the slice is next saved; choosing it here
  does it for every slice at once.

Writing a number as an existing mask or as mask 0 cannot be undone
afterwards, because the pixels can no longer be told apart from the rest
of that mask. Untick *Rewrite the masks files as chosen* to leave the
files as they are: the pixels then keep showing as mask 0.

**Masks and locks files that do not fit the slices.** These files are
not the slices' size or cannot be decompressed. SPIERSedit would read
them as if they were, which can show garbage or fail. *Set these files
aside* renames each file (adding *.damaged* to its name), so it can still
be looked at or recovered. That slice's masks or locks then read as
blank.

**Segment images that do not fit the slices.** These segment images are
the wrong size, not one-byte greyscale images, or cannot be read. Left,
SPIERSedit asks about each one when it reaches that slice. *Set these
files aside* renames them in the same way; that slice's segment then
reads as empty, and Generate can make it again.

**Source images with problems.** Missing or unreadable source images, or
ones of the wrong size or format. Nothing in SPIERSedit can fix these:
put the right files in place. Until then SPIERSedit asks about each one
when it reaches that slice, and can show the slice black instead.

The report has two buttons:

- **Apply and open** makes the fixes that are ticked, then opens the
  project and saves it, recording the result. A *.spe* backup is made
  first, as for any save. Problems that were left (a box unticked, or
  source image problems) are recorded as not passed, and those checks are
  offered again the next time the project is opened.
- **Stop** (the default) does not open the project and changes nothing,
  so you can go away and contemplate your life choices. The project that
  was open stays open.

If a file cannot be changed (for example because another program has it
open), SPIERSedit says which, leaves it as it was, and records that check
as not passed, so it runs again next time.

Checking the open project
-------------------------

*File > Check dataset files...* runs every check on the project that is
open, whether or not it has been checked before. SPIERSedit saves the
current slice first, so the check sees your latest edits. If nothing is
found, a message says so. Otherwise the same report is shown, with
*Apply* and *Cancel* in place of *Apply and open* and *Stop*.

When a fix changes files, the current slice is reloaded, the panels and
3D preview are rebuilt, and the project is saved. The
:ref:`undo history <undohistory>` is cleared, because its steps hold the
files as they were before the fix.

Seeing what has been checked
----------------------------

.. figure:: _static/figure_DCHK3.png
    :align: center
    :width: 60%

    Figure DCHK3. The :ref:`Info panel <info>` after a check, listing each
    check with its result, version and date.

The :ref:`Info panel <info>` lists each check (Figure DCHK3) as *not
run*, *passed* or *problems left*, with the version of the check and the
date it ran. If SPIERSedit has a newer version of a check than the one
that ran, the new version number is shown too, for example *version 1
(now 2)*.

The record is saved in the *.spe* file in a way older versions of
SPIERSedit skip when reading, so a checked project still opens in them.
Versions older than 4.1.0 do not keep the record when they save the
project, though: the check is then offered again the next time the
project is opened in this version.
