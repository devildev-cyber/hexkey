import { expect, it } from "vitest";
import { fromMillimetres, inMillimetres } from "./sizes";

const height = { id: "height", label: "Height", value: 18000, min: 10000, max: 22010, step: 40 };

it("writes tenths as millimetres", () => {
  expect(inMillimetres(8000)).toBe("800");
  expect(inMillimetres(8005)).toBe("800.5");
});

it("takes the nearest allowed size", () => {
  expect(fromMillimetres("1800", height)).toBe(18000);
  expect(fromMillimetres(" 1801,9 ", height)).toBe(18000);
  expect(fromMillimetres("1803", height)).toBe(18040);
  expect(fromMillimetres("5", height)).toBe(10000);
  expect(fromMillimetres("9999", height)).toBe(22000);
});

it("does not guess when no number was typed", () => {
  for (const text of ["", "  ", "wide", "1e999", "8 00"]) {
    expect(fromMillimetres(text, height)).toBeNull();
  }
});
