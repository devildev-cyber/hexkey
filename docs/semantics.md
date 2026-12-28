# Semantics

## Terms

- **Part:** a board with a final position. **Hardware:** dowels and screws. Equal dowels or screws that join the
  same two parts form one hardware group.
- **Movement:** the straight path of a part from outside to its final position.
- **Step:** at most one part, with the hardware that belongs to it. **Order:** the full list of steps.
- **Build:** what has been put together so far.

Lengths are whole tenths of a millimetre. x runs from left to right, y from front to back, z from below to above,
all seen from the front of the finished furniture.

## Collision

Two solids collide when they share some volume. **Contact is never a collision**, because nearly all furniture
parts touch. Positions are whole numbers, so there is no "almost".

A movement is free when nothing already placed shares volume with the space that the part sweeps through, from
far outside to its final position.

Dowels, screws and their holes count as square, as wide as the diameter. A dowel therefore takes up a little more
space than a real one, by the corners of the square.

## A valid order

1. Every movement is free. This includes the hardware.
2. Every new part touches the build.
3. Every hardware group is added in the step that brings the second of its two parts:
   - **Dowels** are pushed into the part that is already there, from the side that the new part comes from. The new
     part then slides over them, so it must arrive along them.
   - **Screws** are driven in after the part has arrived, from their own side. That way must be free. Waiting longer
     can never help, since more parts only block more.
4. The furniture ends standing on its feet, with every part and all hardware in place.

Moving part A onto the build is the same as moving the build onto A. In practice nobody lifts a cabinet onto its
last board, so a part or screw that comes **from below** is only allowed while the build stands upside down.
"From below" is then "from above" for the person doing it. The manual says when to turn the build over, and it
turns from front to back, so left stays left.

## A good order

Many valid orders exist. Hexkey compares them by these counts, the first one first:

1. **Loose parts**, as few as possible. A new part is loose when neither a dowel, nor a screw, nor a groove holds
   it in the step that adds it. A groove holds a part when boards that are already there stop it on two opposite
   sides. The step then says to keep a hand on the part.
2. **Turns**, as few as possible.
3. **Parts from the side**, as few as possible. Arriving from above is easier than from the left, right, front or
   back.
4. **Parts added while upside down**, as few as possible.

The first count was added while building version 0.1. With only the rule that a part must touch the build, the best
order for the bookcase placed its shelves against the back panel, where they would have dropped to the floor.
Touching is still enough for a *valid* order, since a person can hold a part. It is not enough for a good one.

## Three answers

- **Found.** With the best order, or with the best one so far.
- **Impossible.** Proved. Take the finished furniture apart: remove any part that can leave, and repeat. Removing a
  part never blocks another one, so the order of removing does not matter. If some parts are left and none can
  leave, no order exists. Hexkey names a smallest such group and what stops each part on each side. The proof does
  not depend on any time limit.
- **Gave up.** The limit was reached before an order was found or excluded. This says nothing about the design.

"Impossible" always means: for single parts moving in straight lines. A frame with dowels in two directions is a
common example. A person builds two halves and joins them, which Hexkey cannot plan yet.

## Settled rules

**Parts are rigid.** Real boards bend a little, and thin back panels are pushed into place. Hexkey does not allow
that by default. *Reason:* a manual that works with rigid parts works for everyone, while "bend it a little" depends
on strength and patience. A part that is explicitly marked as flexible may become an exception later. The format
has no such mark yet.

**A part in a wrong position is a mistake only when the result differs.** A turned, mirrored or swapped part counts
when the furniture then looks or works differently: another shape, other holes, or a face that is marked as visible
ends up somewhere else. Harmless swaps give no warning. *Reason:* warnings about things that do not matter teach
people to skip the ones that do. The search for such mistakes comes with milestone M6.

**The search for a better order has a time limit.** It keeps the best order found and says plainly when that order
has not been shown to be the best. *Reason:* a working manual now is worth more than a slightly better one much
later, but nobody should take "best so far" for "best". The defaults are 10 seconds and 400,000 states.

## Possible mistakes (planned)

For each mistake, Hexkey will report what the customer would see, the step at which it can no longer be corrected
without taking parts off, and how many steps must be undone. A mistake noticed at once is minor. One noticed at the
last step is serious.
