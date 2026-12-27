# Many aircraft: who lands where, who waits, who gives way

sneed (2026-12-27): "maybe late game we need lots of aircraft make sure it can work properly and the ai is sorted so various air craft can take
off land etc. might need a landing zone as a informal flat area for some air craft etc as a zone too later (or where stuff from orbit might land
with delvieries etc)."

One rule for everything that sets down: the colony's craft, robots, the starship, visitors', raiders' and quest shuttles. Code:
`AirTraffic.h/.cpp` knows the places, `AircraftTraffic.cpp` (`AircraftSystem`) moves the craft by it, `LandingSystem` asks it what is taken.
Tests: `Tests/AirTrafficTests.cpp`. All numbers are ours.

## The room a craft takes

`aircraft.size`: length, width, height in metres; without it a ship's `landLength` x `landWidth`, a boat's hull, or the box round its
`hitSpheres`. **A new flying machine needs only that line.** A place is free when no other craft's box comes within 1 m: those standing,
rolled about, going up, or on their way down to a place kept for them; ground vehicles, wrecks and LandingSystem's shuttles too.

A place is open (`landingCellOpen`, shared with LandingSystem) with no building but pad slabs, no roof, no tree, no deep water or rock, and at
most `maxSlopeM` between its lowest and highest cell.

## Who gets which place

A craft that wants to land asks. Its place is then kept for it (`cleared`) until it stands there. In this order:

1. where it took off, if nothing was built there and nobody stands on it;
2. a free pad (any storey), one with a free hangar behind it first. A pad takes one craft for each 16 m of its length and width. A pad before
   a full hangar is never given away: nothing could get out;
3. the landing zone, packed row by row from its lowest corner so that as many as can have room;
4. the pad of a craft that is away (that one then finds another);
5. open ground, the nearest: at once when there is neither pad nor zone, else after 20 s of waiting or with less than 8 % fuel.

Robots and other sides' craft go home (1) or to open ground (5). Visitors' shuttles are buildings while they stand, so they can't use slabs:
the zone, else open ground.

Those with nowhere to go circle in a stack of four layers 8 m apart, low on fuel first, then longest waiting. They ask again twice a second.
A place that was given is looked at again every second: built over, destroyed or taken by somebody flown by hand, the craft goes round again,
even while it comes down, as long as it is over 3 m up.

## Keeping apart

Each step every craft on autopilot looks 6 s ahead at those that go before it: falling or flown by hand, then going straight up or down, then
with people aboard, then the older one. It passes over or under (metres apart: half of both heights and 5 m), slows down when there is no time
for that, and goes round a craft that is landing or taking off, never under the one or over the other. When two are all but in
each other the one that goes first moves too. A craft waits a moment (6 s at most) before it lifts while another
is over it, and hangs in the air while another is under it. Hulls that would touch all the same are borne apart. Last comes the hard rule: a step
that would put two hulls into each other isn't made, the one that gives way stays where it was (then the other too). Nothing is ever done to the
player's own flying.

It also looks 3 s ahead at the ground, roofs and masts: up in time, slower if it can't climb that fast.

Among others (anyone within 60 m of it or its place) a craft goes straight up over its own place, crosses at a height of its own (four layers) and
comes straight down over the place it goes to. Alone it glides in and out as before.

## People underneath

The downwash drives everybody out from under it at 6 m a second (never in one jump; slower than that, people walked back against it). It
hangs 3 m up until they are out, a minute at most.

## Fuel and damage

The colony's craft on patrol turn home with fuel for the way (and half as much again, half a minute and 10 % of the tank) or below 30 % health. Dry, or with
its rider gone, a craft comes down where it is, or on the nearest open ground when something is under it.

## Hangars

A building with `aircraftStand: {length, width, height}` (the biggest craft that fits, metres; `Standable`, not solid) is a stand: its middle
is where the craft's middle goes, its facing where the nose points, out of the door. The pad's middle, the door and the stand lie on one straight
level line (at most 45 m). Nothing may stand between them but doors, across the craft's width and 0.3 m each side.

A craft of the colony's that stands 15 s on such a pad with nobody near it is rolled backwards into the hangar (1.2 m/s, phase `Taxiing`). It
waits at the door until it is open. Any take-off from under a roof (patrol, trip, work flight, a rider getting on) first rolls it straight out, to the pad or
the first open place. With no way out, or something parked before the door, the order is refused with the reason.

## Roof pads

Pad slabs on any storey are a pad like any other. People get in from the storey it stands on, so it needs stairs or a lift, and no roof over it.

## Goods from orbit

With a landing zone painted, orbital traders' goods, pods sent without a cell to aim at and quest goods come down in it, on the open cell nearest
its middle and clear of craft. Without one, as before (the trade beacon, the map's middle, the colony's middle). Resource pods still crash anywhere: that is the event.

## Saves

Section `aircraft` 7: `cleared`, `padLevel`, `waitSince`, `rollX/Y/Yaw`, `rollThen`. A save in mid-air plays on the same.
