.. _advancedprefs:

Advanced Prefs
==============

The *Advanced Prefs* option on the *File* menu give access to a dialog
(titled *Global Settings*) with some of SPIERS' more esoteric settings.
These are global (rather than per-dataset) settings; some only take
effect when datasets are opened (e.g. maximum memory for undo and
cache).

*Maximum memory for undo*: Controls the maximum size of the undo stack.
Each undo step keeps only the pixels that changed (compressed), not a
copy of the slice, and the stack is wiped every time a multi-slice
operation is executed, so the default of 512 Mb is ample. For computers with limited RAM this
can safely be reduced, although of course this means that fewer Undo's
will be possible. A :ref:`3D brush <3dbrush>` stroke's undo step also
holds the pixels it changed on the other slices; the newest steps are
always kept, even when one alone is larger than this limit. The
:ref:`undohistory` panel shows how much of the limit is in use.

*Undo Timer Interval*: Determines how many seconds' worth of actions are
clumped into a single undo event. If the amount of memory for the undo
stack is reduced, it may be worth increasing this value to allow bigger
undo steps and hence to allow stepping further back in time.

*Maximum memory for cache*: SPIERSedit keeps copies of all files it
loads (source images, working images etc) in a 'cache'. Use of this
cache greatly speeds subsequent access to files. The maximum size for
the cache is set here; it is recommended that it should be set as high
as the system reasonably allows; approximately one half of total system
RAM might be a good guideline. Be aware that this may make the opening
of multiple copies of SPIERSedit problematic.

*Tune Cache for Rendering*: If ticked, the cache preferentially stores
working images, mask data etc rather than source images. If the latter
are relatively large (e.g. colour images at twice resolution of working
images) this can give substantial performance increases while rendering,
as it may enable the entire dataset to fit within the cache. The
downside is that it will reduce performance for 'leafing through' the
dataset.

*File compression*: Controls how working images, mask data and
lock/selection data are written to disk. Setting to 'off' produces large
files, but normally results in faster disk operations. If set to 'low'
or 'high' these files are compressed when written back to disk (i.e. the
compression only happens if/when they change). 'low' compression offers
substantial space savings over 'none' (typically a factor of 5-10),
'high' may increase compression factor a little over 'low'. High
settings produce extra processor load (compression/decompressing data),
so will normally slow many operations down. The default setting of 'low'
will be best in most cases.

*(Re)compress source files now:* Allows the user to recompress the
source images; this is the only exception to SPIERSedit's rule that it
never changes source images, so should be used with caution. Behaviour
is controlled by the file compression slider - if this is 'off' then
this button converts all source images to '.bmp' format. If slider is
set to 'low' images are converted to '.png' format (normally around one
half of the size of '.bmp' files). If the slider is set to 'high' images
are converted to '.jpg' format, which will be substantially smaller
again. '.jpg' images are saved at maximum fidelity, so artefacts should
be negligible; repeated conversion back and forward between high and
low/off is not recommended though, as this could build up artefacts with
each conversion. Compression of source images to 'jpg' format is not
normally recommended, but may be an acceptable means of saving disk
space once the user is confident that all generation operations have
been completed.
Each image is written in its new format before the original is
deleted: an image that cannot be read or written is left as it was, and
a message at the end says how many. Pressing *Escape* stops it after the
image in hand: the images done so far are in the new format, the others
as they were, and the dataset works with both.

*(Re)compress working files now:* Applies the current file compression
level (see above) to all working files. Pressing *Escape* stops it after
the slice in hand: the slices done so far use the new level, the others
keep the old one, and the dataset works as before.

*Cache compression*: SPIERSedit can compress files when storing them in
its internal cache (see above). This trades off processing speed against
memory usage, but it may enable the entire dataset to fit in the cache,
which can in itself increase performance substantially. If cache
compression is set to low around 4-5 times more files will fit in the
cache – it set to high this figure will reach perhaps 7-8 times. Note
that if you set cache compression to 'high' then colour images are
cached using the lossy JPEG algorithm - there may be slight artefacts
which can in theory (though probably not in practice) make their way
into your datasets via slice-generation. Cache Compression should
normally be turned off, but may be worth trying on machines with limited
memory. Note that changing this setting empties the cache, so will not
provide an instant performance increase!

*Autosave frequency*: Controls how often the SPIERSedit settings file
(.spe) is saved. Each autosave also generates a backup copy of the
settings file (see *Settings File Backups*), so a short autosave
interval gives both more frequent saves and a finer-grained set of
recovery points. The default of 5 minutes is normally more than
sufficient.

*3D preview priority*: Controls how the rebuild of the 3D preview shares
the computer with painting. *Low* (the default) runs the rebuild at the
lowest priority and pauses it while you paint - from pressing the mouse
button to releasing it, and while a 3D brush stroke is being applied - so
painting stays smooth. *Normal* also pauses while you paint, but otherwise
lets the rebuild compete equally with the rest of the program. *High*
keeps the rebuild going while you paint, so the preview is up to date
sooner but painting may be less smooth on large datasets. The change
takes effect straight away, including on a rebuild already in progress.

*Clear Recent Files List*: This button removes everything from the *Open
Recent* list on the *File* menu.

*Theme*: The *Appearance* group at the bottom of the *Global Settings*
dialog selects the application colour theme - *Follow system*, *Dark* or
*Light*. Unlike the other settings on this dialog, the theme setting is
shared across the SPIERS applications (SPIERSedit, SPIERSview and
SPIERSalign): changing it here also changes it for the
others, so all the SPIERS applications on a machine can be kept in a
consistent, matching theme. The change takes effect in SPIERSedit
immediately on clicking *OK* - no restart required; other SPIERS
applications will pick up the new theme the next time they are started.
Each of the other two applications also provides the same Theme option
in its own preferences dialog if you would prefer to set it from there
instead. In both themes the menu and toolbar icons are coloured to stand
out clearly (a contrast of at least 4.5:1, the WCAG AA level) against the
menus, the toolbar and the highlighted item. In the *Light* theme the
highlighted menu item and the selected mode button on the toolbar are shown
in pale blue with a blue border.