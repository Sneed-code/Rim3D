#!/bin/sh
# The compiler launcher of the Linux builds on GitHub: ccache, but Save.cpp and Replay.cpp one after the other. Each of them takes 8 to 10 GB;
# both at once with two more files beside them used up the runner's 16 GB, and GitHub lost the machine after 50 minutes (2026-12-27).
case " $* " in
  *Private/Save.cpp*|*Private/Replay.cpp*) exec flock "${TMPDIR:-/tmp}/rim3d-big-file.lock" ccache "$@" ;;
  *) exec ccache "$@" ;;
esac
