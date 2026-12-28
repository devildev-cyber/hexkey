import { describe, expect, it } from "vitest";
import type { Plan, Scene, Step } from "./api";
import { extentOf, finished, momentOf, shiftTowards } from "./movement";

const scene: Scene = {
  name: "Table",
  description: "",
  parameters: [],
  panels: [
    { id: "leg", name: "Leg", boxes: [[0, 0, 0, 100, 100, 1000]], edges: [] },
    { id: "top", name: "Top", boxes: [[0, 0, 1000, 2000, 500, 1200]], edges: [] },
  ],
  hardware: [
    {
      id: "dowels",
      name: "Dowel",
      type: "dowel",
      panels: ["leg", "top"],
      from: "above",
      diameter: 80,
      length: 300,
      at: [[50, 50, 1000]],
    },
    {
      id: "screws",
      name: "Screw",
      type: "screw",
      panels: ["top", "leg"],
      from: "above",
      diameter: 70,
      length: 500,
      at: [[50, 50, 1200]],
    },
  ],
};

const step = (changes: Partial<Step>): Step => ({
  turn: false,
  upside_down: false,
  dowels: [],
  panel: null,
  from: null,
  screws: [],
  loose: false,
  ...changes,
});

const plan: Plan = {
  outcome: "found",
  message: "",
  proven_best: true,
  locked: [],
  obstacles: [],
  steps: [
    step({ panel: "leg" }),
    step({ dowels: ["dowels"], panel: "top", from: "above", screws: ["screws"] }),
    step({ turn: true, upside_down: true }),
    step({ turn: true }),
  ],
};

const shiftOf = (index: number, time: number, id: string) =>
  momentOf(scene, plan, index, time).items.find((item) => item.id === id)?.shift;

describe("a step in the 3D view", () => {
  it("measures the furniture", () => expect(extentOf(scene)).toBe(2000));

  it("shows only what is there already", () => {
    expect(momentOf(scene, plan, 0, 0).items).toEqual([
      { id: "leg", isNew: true, shift: [0, 0, 0] },
    ]);
  });

  it("ends with everything in its final place", () => {
    for (let index = 0; index < plan.steps.length; index += 1) {
      for (const item of momentOf(scene, plan, index, 1).items) {
        expect(item.shift).toEqual([0, 0, 0]);
      }
    }
  });

  it("brings dowels first, then the part, then the screws", () => {
    expect(shiftOf(1, 0, "dowels")).toEqual([0, 0, 600]);
    expect(shiftOf(1, 0, "top")).toEqual([0, 0, 1100]);
    expect(shiftOf(1, 0.3, "dowels")).toEqual([0, 0, 0]);
    expect(shiftOf(1, 0.3, "top")?.[2]).toBeGreaterThan(0);
    expect(shiftOf(1, 0.7, "top")).toEqual([0, 0, 0]);
    expect(shiftOf(1, 0.7, "screws")?.[2]).toBeGreaterThan(0);
  });

  it("keeps the screws outside the part while it moves", () => {
    for (const time of [0, 0.2, 0.4, 0.6, 0.8]) {
      expect(shiftOf(1, time, "screws")?.[2]).toBeGreaterThanOrEqual(
        shiftOf(1, time, "top")?.[2] ?? 0,
      );
    }
  });

  it("turns the build over and back", () => {
    expect(momentOf(scene, plan, 1, 1).turned).toBe(0);
    expect(momentOf(scene, plan, 2, 0).turned).toBe(0);
    expect(momentOf(scene, plan, 2, 1).turned).toBe(1);
    expect(momentOf(scene, plan, 3, 0).turned).toBe(1);
    expect(momentOf(scene, plan, 3, 1).turned).toBe(0);
  });

  it("shows the finished furniture after the last step", () => {
    expect(momentOf(scene, plan, 99, 0)).toEqual(finished(scene));
    expect(finished(scene).items).toHaveLength(4);
  });

  it("knows the six sides", () => {
    expect(shiftTowards("left", 5)).toEqual([-5, 0, 0]);
    expect(shiftTowards("front", 5)).toEqual([0, -5, 0]);
    expect(shiftTowards("below", 5)).toEqual([0, 0, -5]);
  });
});
