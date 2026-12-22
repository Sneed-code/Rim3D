# Where this module lives now

The generator is part of the sim: `game/Plugins/ColonySim/Source/ColonySim/` `Public/ColonySim/ForestGen.h` and
`Private/ForestGen.cpp`, its rules `data/defs/Rules/ForestRules.json`, its tests
`game/Plugins/ColonySim/Tests/ForestGenTests.cpp`. How it reaches the map and the screen: `docs/design/procgen.md`.

This folder keeps the command line tool (it builds the sim's own source) and the preview renderer.
