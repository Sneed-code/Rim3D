# 0013: Free hand mode is first person

Date: 2026-12-04. Asked by sneed.

**Decision.** Free hand mode (J) looks through the colonist's own eyes. It is the second exception to 0012 (third person
only), after the scope view. The camera rides the head (as the body bows and kneels for something low), the head itself
is folded away in the body's animation so the view is never from inside it (strand hair and headgear are hidden but
still cast shadows), and the body turns to face where you look, like an aimed gun. `FreeHand.FirstPerson 0` gives the
old third-person free hand. Everything else stays third person.

**Why.** sneed: "make it so when i use j (grippy mode) its first person view." Reaching for, gripping and carrying
things with one hand reads far better from the eyes.
