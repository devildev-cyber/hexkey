export type Side = "left" | "right" | "front" | "back" | "below" | "above";
export type Point = [number, number, number];

export interface Parameter {
  id: string;
  label: string;
  value: number;
  min: number;
  max: number;
  step: number;
}

export interface Panel {
  id: string;
  name: string;
  boxes: [number, number, number, number, number, number][];
  edges: [number, number, number, number, number, number][];
}

export interface Hardware {
  id: string;
  name: string;
  type: "dowel" | "screw";
  panels: [string, string];
  from: Side;
  diameter: number;
  length: number;
  at: Point[];
  head_diameter?: number;
  head_height?: number;
}

/** All lengths are whole tenths of a millimetre. */
export interface Scene {
  name: string;
  description: string;
  parameters: Parameter[];
  panels: Panel[];
  hardware: Hardware[];
}

export interface Step {
  turn: boolean;
  upside_down: boolean;
  dowels: string[];
  panel: string | null;
  from: Side | null;
  screws: string[];
  loose: boolean;
}

export interface Plan {
  outcome: "found" | "impossible" | "gave-up";
  message: string;
  proven_best: boolean;
  steps: Step[];
  locked: string[];
  obstacles: { panel: string; from: Side; blocked_by: string[] }[];
}

export type Manual =
  | { status: "bad-design"; problems: string[]; scene: null; plan: null; pages: null }
  | { status: "impossible" | "gave-up"; problems: string[]; scene: Scene; plan: Plan; pages: null }
  | { status: "rejected"; problems: string[]; scene: Scene; plan: Plan; pages: null }
  | { status: "found"; problems: string[]; scene: Scene; plan: Plan; pages: string[] };

export interface Sample {
  id: string;
  name: string;
  description: string;
}

export type Settings = Readonly<Record<string, number>>;

async function check(response: Response): Promise<Response> {
  if (response.ok) return response;
  let message = `The server answered with status ${response.status}.`;
  try {
    const body = (await response.json()) as { error?: string };
    if (body.error) message = body.error;
  } catch {
    // The answer was not from Hexkey itself. The status has to do.
  }
  throw new Error(message);
}

function post(path: string, design: string, settings: Settings, signal?: AbortSignal) {
  return fetch(path, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ design, settings }),
    ...(signal ? { signal } : {}),
  }).then(check);
}

export const listSamples = async () =>
  (await (await fetch("/api/samples").then(check)).json()) as Sample[];

export const loadSample = async (id: string) =>
  (await fetch(`/api/samples/${encodeURIComponent(id)}`).then(check)).text();

export const makeManual = async (design: string, settings: Settings, signal: AbortSignal) =>
  (await (await post("/api/manual", design, settings, signal)).json()) as Manual;

export const makePdf = async (design: string, settings: Settings) =>
  (await post("/api/pdf", design, settings)).blob();
