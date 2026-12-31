.. _undohistory:

Undo History
============

The *Undo History* panel lists the changes that can be undone and redone,
and lets you go back, or forward, several steps at once. It sits on the
left of the main window, below the *Main Toolbox* and *Slice Selector*
panels, and is shown or hidden with *Undo History* on the *Window* menu
(or the panel's close button).

The list
--------

Each row is one step of the undo history: one press of *Undo* (*Ctrl-Z*)
or *Redo* (*Ctrl-Y*). The first line says what the step was, for example:

- *Start*: the oldest state kept. It cannot be undone.
- *Edited masks, segments*: brush editing on one slice. Edits are grouped
  into one step every few seconds (the *Undo Timer Interval* in
  :ref:`advancedprefs`).
- *Go to slice 7*: moving to another slice.
- *3D stroke (14 other slices)*: a whole :ref:`3D brush <3dbrush>` stroke,
  on every slice it reached.
- *Copy curves to selected slices*, *Interpolate curve*, *Automate
  curve* and the other curve commands: one step each, covering every
  slice the command changed. Like any step, it can be undone and redone.
- *Rename curve*, *Recolour curve*, *Change curve shape* (open, closed or
  filled), *Link curve to segment*, *Move curve up*, *Move curve down*:
  changes made in the Curves panel, one step each.
- *Add curve*, *Delete curve*: adding or deleting a curve. Undoing a
  delete puts the curve back where it was in the list, with its name,
  colour, settings and points on every slice. Deleting a curve also takes
  it out of any output object, and deletes an output object left with
  nothing in it; undoing the delete puts the output objects back too.
- *New output object*, *Group output objects*, *Delete output objects*,
  *Move output object up* or *down*, *Ungroup output objects*, *Move
  output objects to group*, and the settings changed by double-clicking an
  output object (*Rename output object*, *Recolour output object*, *Set
  output object key*, *Set output object resample*, *Show or hide output
  object*, *Merge output objects*): the Output panel's commands, one step
  each.
- *Set slices per mm*, *Set pixels per mm*, *Set edge down*, *Set edge
  left*, *Mirror output*, *Set first output slice*, *Set last output
  slice*, *Set XY downsampling*, *Set Z downsampling*, *Set pixel
  sensitivity*: the Output panel's settings. Changes to the same setting
  one after another, such as holding a spin box arrow or typing a number,
  make one step; changing another setting, or any other edit, starts a
  new one. Each click of *Mirror* is its own step.
- *Rename mask*, *Recolour mask*, *Set mask contrast*, *Show or hide mask*,
  *Lock or unlock mask*, *Show masks*, *Hide masks*, *Lock masks*, *Unlock
  masks*, *Allow writing to masks*, *Stop writing to masks*, *Move mask up*
  or *down*: changes made in the Masks panel and its menu, one step each.
- *Rename segment*, *Recolour segment*, *Activate or deactivate segment*,
  *Lock or unlock segment*, *Activate segments*, *Deactivate segments*,
  *Lock segments*, *Unlock segments*, *Move segment up* or *down*: the same
  for segments. Choosing the current mask or segment is not a step.
- *Set linear red* (green, blue, global), *Invert linear generation*, *Set
  range base* or *top*, *Drag segment range*, *Distribute segments over
  range*, *Set range hard fill*, *Set range selected only*, *Lock hidden
  masks for generation*, *Set LCE boost* (radius, adjustment), the gradient
  settings and the radial settings (*Set radial centre*, centre X and Y,
  radius, adjustment): changes to the generation settings. As for the Output
  panel, a run of changes to one setting, or one drag in the range
  histogram, is one step. With *Generate auto* ticked, the step also holds
  the regenerated images of every selected slice, so Undo puts back both,
  and a run is still one step. If SPIERSedit asks about undo memory (see
  *Generate* below), it asks once for the run or the drag. The machine
  learning settings are not undo steps.
- *Generate linear*, *Generate range*, *Generate LCE*, *Radial correction*,
  *Generate gradient*: pressing *Generate*. The step holds every selected
  slice the generation changed, so Undo puts them all back. Like the 3D
  brush, if keeping this could need more than 1 GB of memory, SPIERSedit
  asks first; choosing *No undo* clears the undo history instead.
  Machine learning generation is not an undo step yet.

The second line gives the slice the step was made on, the time, and the
memory the step uses. A step keeps only the pixels that changed, so a
slice change or a small brush stroke uses very little memory, and a
large edit more.

The oldest step is at the top. The current state is shown in **bold**.
Steps that have been undone, and can be redone, are listed below it in
grey italics.

Edits not yet stored
--------------------

Brush edits become a step only when the undo timer next fires, every few
seconds. If you press *Undo* or *Redo* before then, the edits are stored
as a step first, so they are never lost without a step to undo:

- *Undo* stores them and then undoes them: the slice goes back to how it
  was before them, and *Redo* puts them back.
- *Redo* stores them and keeps them. As with any new edit, the steps that
  could be redone are then lost, so there is nothing left to redo.

Restoring a step
----------------

Select a row and click *Restore*, double-click the row, or right-click it
and choose *Restore*:

- On a step that can be undone, *Restore* undoes that step and every
  later one, just as if *Undo* were pressed that many times. The steps
  undone can then be redone.
- On a greyed step, *Restore* redoes every step up to and including it.

If restoring takes more than a second (for example, several large 3D
strokes), a progress dialog shows until it is done.

Edits made since the last step are stored as a step first.

Memory and clearing the history
-------------------------------

Below the list the panel shows the number of steps that can be undone and
redone, the memory they use, the limit (*Maximum memory for undo* in
:ref:`advancedprefs`) and the memory remaining, with a bar showing how
much of the limit is used. When the history is over the limit the oldest
steps are dropped, but the newest steps are always kept, so a large step
such as a big 3D stroke can take the history over the limit for a while.
If dropping steps leaves a move to another slice as the oldest step, it
is dropped too: the history then starts on the slice you moved to, as it
was when you arrived.

*Clear History* deletes every undo and redo step, after asking; the
current state becomes the start of the history. This frees the memory
the steps used, and changes nothing in the dataset.
