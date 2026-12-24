.. _3dbrush:

3D Brush
========

The SPIERSedit brush normally affects only single slices of the dataset.
It can however be used in 3D mode, where the round brush becomes a
sphere and the square brush a cube, centred on the pixel clicked. They
extend through the stack as far as they do across the slice: the Brush
Size setting on the toolbar is the sphere's radius, and the cube is as
deep as it is wide, using the pixel and slice spacing set for the
dataset. 3D brush mode is toggled on using the *3D Brush* button on the
toolbar, or the *3D Brush* command on the *Brush* menu.

On the slice being edited, the 3D brush paints the same pixels as the
normal brush of the same shape. On the other slices it paints the
pixels that are at least half inside the sphere or cube where it
crosses that slice, so the brush stays centred on the clicked pixel on
every slice. A round brush of size 2 or 3 keeps the small hand-drawn shape
of the normal brush (a cross at size 2), and no other slice goes beyond
it.

The 3D brush works in the same way as the normal brush, and can be used
in any mode. The only difference is that it affects multiple slices.

While the mouse button is held down, the brush paints the current slice
only, so it follows the mouse as quickly as the normal brush. When the
button is released, SPIERSedit applies the same path to every other
slice the sphere reaches, showing a progress dialog. Pressing *Escape*,
or closing the dialog, cancels the stroke: the whole stroke is removed,
from the current slice as well as from the slices already done.

A whole 3D stroke is a single undo step: *Undo* removes it from every
slice it reached, and *Redo* puts it back. This is usually quick, but
slices that are not in memory must be read from disk; if it takes more
than a second, a progress dialog shows until it is done. SPIERSedit
keeps only the pixels the stroke changed. If a very large brush, dragged a long way
over a large dataset, could need more than 1 GB of memory for its undo
data, SPIERSedit asks before applying it:

- *Keep undo*: the stroke can be undone as usual. If its undo data is
  larger than the *Maximum memory for undo* setting, older undo steps
  are dropped to make room, but this one is kept.
- *No undo*: nothing is stored, so the stroke cannot be undone, and
  *Escape* stops it without removing what is already done. The undo
  history is cleared, because undoing earlier steps would no longer
  give a consistent dataset.

Tick *Don't ask again this session* to keep the answer until SPIERSedit
is closed. Pressing *Escape* in this question keeps undo.

The 3D brush provides another quick means of rapidly masking large areas
over many slices, deleting objects in 3D, and has many other
applications.