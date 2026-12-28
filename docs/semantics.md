# Semantics

## Terms

- **Part:** a solid shape with a final position. **Hardware:** screws, dowels, cam locks and hinges.
- **Movement:** the path a part or group takes from outside to its final position.
- **Step:** one or more parts added with their movements, hardware and tools.
- **Order:** the full list of steps. **Group:** parts joined first and then moved together.

## A valid order

1. Every movement is free of collisions with everything already placed.
2. Every new part touches the build.
3. The hardware for a step can be reached with its tool.
4. The unfinished furniture stays together and upright, or the step says a second person must hold it.

Rules 1 and 2 are in the prototype, for straight movements of single parts.

Moving part A onto a group is the same as moving the group onto A. An order that ends with "slide the bottom
board on from below" therefore means "turn the build over". Hexkey must show the turn.

## A good order

Many valid orders exist. Prefer, in this sequence: no second person, fewer turns, parts arriving from above,
repeated steps next to each other, and steps that show the reader what the finished piece will be.

## Possible mistakes

A part can be **used wrongly** when a turned, mirrored or swapped version also fits without a collision and
the result is different. For each mistake, report:

- what the customer would see, such as the cut-out facing forward;
- the step at which it can no longer be corrected without taking parts off;
- how many steps must be undone.

A mistake noticed at once is minor. One noticed at the last step is serious.

## Open decisions

- **How much force is allowed.** Real panels bend a little, and back panels are pushed into place.
- **What counts as different.** A shelf placed upside down matters only if one face looks different.
- **When to stop searching** for a better order, and what to say about the ones not examined.
