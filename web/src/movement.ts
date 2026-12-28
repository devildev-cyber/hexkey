import type { Hardware, Plan, Scene, Side } from "./api";

export type Vector = [number, number, number];

/** Where one part or one kind of hardware is at a moment of a step. */
export interface Placement {
  id: string;
  /** Added in the current step. */
  isNew: boolean;
  /** How far away from its final place, in the furniture's own directions. */
  shift: Vector;
}

export interface Moment {
  items: Placement[];
  /** 0 stands on its feet, 1 stands upside down. */
  turned: number;
}

const DIRECTIONS: Record<Side, Vector> = {
  left: [-1, 0, 0],
  right: [1, 0, 0],
  front: [0, -1, 0],
  back: [0, 1, 0],
  below: [0, 0, -1],
  above: [0, 0, 1],
};

export function shiftTowards(side: Side, distance: number): Vector {
  const [x, y, z] = DIRECTIONS[side];
  // Adding 0 turns -0 into 0.
  return [x * distance + 0, y * distance + 0, z * distance + 0];
}

/** Slow at both ends. */
function smooth(t: number): number {
  const x = Math.min(1, Math.max(0, t));
  return x * x * (3 - 2 * x);
}

/** The largest size of the furniture. */
export function extentOf(scene: Scene): number {
  const boxes = scene.panels.flatMap((panel) => panel.boxes);
  return Math.max(
    ...[0, 1, 2].map(
      (axis) =>
        Math.max(...boxes.map((box) => box[axis + 3] ?? 0)) -
        Math.min(...boxes.map((box) => box[axis] ?? 0)),
    ),
  );
}

/**
 * The build during a step. Time runs from 0 to 1: turn over, push in the dowels, bring the part,
 * drive in the screws. Things that a step does not need take no time.
 */
export function momentOf(scene: Scene, plan: Plan, index: number, time: number): Moment {
  const step = plan.steps[index];
  if (!step) return finished(scene);
  const extent = extentOf(scene);
  const hardware = new Map(scene.hardware.map((piece) => [piece.id, piece]));

  const phases = [
    { name: "turn", takes: step.turn ? 1.2 : 0 },
    { name: "dowels", takes: step.dowels.length > 0 ? 0.6 : 0 },
    { name: "panel", takes: step.panel && step.from ? 1.2 : 0 },
    { name: "screws", takes: step.screws.length > 0 ? 0.8 : 0 },
  ] as const;
  const total = phases.reduce((sum, phase) => sum + phase.takes, 0);
  /** How much of a phase is done, from 0 to 1. */
  const done = (name: (typeof phases)[number]["name"]): number => {
    let at = time * total;
    for (const phase of phases) {
      if (phase.name === name) return phase.takes === 0 ? 1 : smooth(at / phase.takes);
      at -= phase.takes;
    }
    return 1;
  };

  const items: Placement[] = [];
  for (const past of plan.steps.slice(0, index)) {
    for (const id of [...past.dowels, past.panel, ...past.screws]) {
      if (id !== null) items.push({ id, isNew: false, shift: [0, 0, 0] });
    }
  }
  const outside = step.from ? shiftTowards(step.from, extent * 0.55 * (1 - done("panel"))) : null;
  for (const id of step.dowels) {
    const away = (hardware.get(id)?.length ?? 0) * 2 * (1 - done("dowels"));
    items.push({ id, isNew: true, shift: step.from ? shiftTowards(step.from, away) : [0, 0, 0] });
  }
  if (step.panel !== null) {
    items.push({ id: step.panel, isNew: true, shift: outside ?? [0, 0, 0] });
  }
  for (const id of step.screws) {
    const screw = hardware.get(id) as Hardware;
    const away = shiftTowards(screw.from, screw.length * 1.6 * (1 - done("screws")));
    // Until the part has arrived, its screws travel with it.
    const base = screw.panels[0] === step.panel && outside ? outside : [0, 0, 0];
    items.push({
      id,
      isNew: true,
      shift: [away[0] + (base[0] ?? 0), away[1] + (base[1] ?? 0), away[2] + (base[2] ?? 0)],
    });
  }
  const after = step.upside_down ? 1 : 0;
  const turned = step.turn ? 1 - after + (2 * after - 1) * done("turn") : after;
  return { items, turned };
}

export function finished(scene: Scene): Moment {
  const ids = [...scene.panels, ...scene.hardware].map((item) => item.id);
  return { items: ids.map((id) => ({ id, isNew: false, shift: [0, 0, 0] })), turned: 0 };
}
