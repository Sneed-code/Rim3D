# What feet throw up

One rule for everything that walks (`colony::footfall`): by the ground, the speed and the weight. Dust or sand off dry ground
when it runs, clods off mud or soaked earth, powder off snow, spray off puddles and shallow water (not past the knee). Rock and
laid floors give dust only at a hard landing; a walk on dry earth stirs nothing. Landing from a jump adds its fall.

`UGroundTouchSubsystem` steps at the same strides as the step sounds and draws each with `UBlastFxSubsystem::AddFootSpray`: a few
small sprites, and none once half the effects budget is in use. Console `GroundTouch.Feet`.
