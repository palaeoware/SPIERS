#------------------------------------------------------------------------------------------------
# SPIERSview test programs (not part of SPIERS.pro: shadow build them, see tests/scripts)
#   viewcore        tst_viewcore: characterisation tests driving a real SPIERSview window
#   surfacing       tst_surfacing: SliceSurfacer, the threaded marching cubes
#   surfacepatches  tst_surfacepatches: SurfacePatches, normals and patches
#   sliceupdates    tst_sliceupdates: surfaces updated near edited slices
#   spvfilecheck    tst_spvfilecheck: spvFileProblem()
#------------------------------------------------------------------------------------------------

TEMPLATE = subdirs

SUBDIRS = \
    viewcore \
    surfacing \
    surfacepatches \
    sliceupdates \
    spvfilecheck \
    projectunit
