# People who join later come dressed (2026-12-23)

Found by simulating years of play: since the first colonists' clothes moved to their pawn kind (`CrashlandedSettler`), everybody
who joined after the start (wanderers, crash survivors, quest refugees) arrived naked and could freeze in the first cold night.
`Sim::dressJoiner` now dresses them in what the scenario's first colonists wear; nudists stay as they are.

Sim only, nothing new in saves. The packed branches carry the same fix, plus a warm hat in the cold.

Dressed newcomers play one of the save tests' games differently, which brought out the turning bug PR 725 fixes (a loaded game
turned a pawn's aim a hair differently). That one commit of 725 is in here too, unchanged, so either can merge first.
