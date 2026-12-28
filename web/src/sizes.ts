import type { Parameter } from "./api";

/** Tenths of a millimetre as millimetres: 8005 is "800.5". */
export function inMillimetres(size: number): string {
  return String(size / 10);
}

/** The size that the design allows and that is nearest to what was typed, or null for nonsense. */
export function fromMillimetres(text: string, parameter: Parameter): number | null {
  const typed = Number(text.trim().replace(",", "."));
  if (text.trim() === "" || !Number.isFinite(typed)) return null;
  const { min, max, step } = parameter;
  const last = min + Math.floor((max - min) / step) * step;
  const steps = Math.round((typed * 10 - min) / step);
  return Math.min(last, Math.max(min, min + steps * step));
}
