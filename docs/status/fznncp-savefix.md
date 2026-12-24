# fznncp-savefix: saves with a building where rock was mined out

A game could be saved but not loaded again ("the save has a building that no longer fits on the map") as soon as anything
was built on a cell where rock had been mined out: loading put the buildings back before it opened the mined rock. Main had
this since mining and saving met. Loading opens the rock first now, so saves refused before load too; the save format is
the same. Test: `Mining: what is built where rock was mined out comes back from a save`.

The packed branches get the same fix through `claude/project-thread-fznncp-sky` (fix 20 there); the two texts are equal, so
a merge of both is clean or trivial.
