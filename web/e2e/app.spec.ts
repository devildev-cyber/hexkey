import { readFile } from "node:fs/promises";
import type { Page } from "@playwright/test";
import { expect, test } from "@playwright/test";

const page1 = (page: Page) => page.locator("img.page").first();
const status = (page: Page) => page.getByRole("status");

let problems: string[] = [];

test.beforeEach(async ({ page }) => {
  problems = [];
  page.on("pageerror", (error) => problems.push(error.message));
  page.on("console", (message) => {
    if (message.type() === "error") problems.push(message.text());
  });
  await page.goto("/");
  await expect(status(page)).toContainText("It can be assembled");
});

test.afterEach(() => {
  expect(problems).toEqual([]);
});

test("change the width and get a correct new manual", async ({ page }, info) => {
  await expect(page1(page)).toHaveAttribute("alt", /800 × 280 × 1800 mm/);
  await page.getByLabel("Width", { exact: true }).fill("600");
  await page.getByLabel("Width", { exact: true }).press("Enter");
  // The old manual cannot be printed for the new width.
  await expect(page.getByRole("button", { name: "Print" })).toBeDisabled();
  await expect(page1(page)).toHaveAttribute("alt", /600 × 280 × 1800 mm/);
  await expect(status(page)).toContainText("replayed all 9 steps");
  await expect(page.getByRole("button", { name: "Print" })).toBeEnabled();

  // The parts list has the new sizes: 600 mm less two sides of 18 mm.
  const parts = await page.locator("img.page").nth(1).getAttribute("src");
  expect(decodeURIComponent(parts ?? "")).toContain("564 × 266 × 18 mm");

  const waiting = page.waitForEvent("download");
  await page.getByRole("button", { name: "Download PDF" }).click();
  const download = await waiting;
  expect(download.suggestedFilename()).toBe("Bookcase.pdf");
  const file = await readFile(await download.path());
  expect(file.subarray(0, 5).toString()).toBe("%PDF-");
  await info.attach("manual", { body: file, contentType: "application/pdf" });
});

test("printing gives one A4 sheet for each page of the manual", async ({ page }, info) => {
  await page.getByRole("button", { name: "Next" }).click();
  const count = await page.locator("img.page").count();
  const printed = await page.pdf({ preferCSSPageSize: true });
  expect(printed.toString("latin1").match(/\/Type \/Page\b(?!s)/g)).toHaveLength(count);
  await info.attach("printed", { body: printed, contentType: "application/pdf" });
});

test("the sliders change the furniture", async ({ page }) => {
  const slider = page.getByLabel("Height slider");
  await slider.focus();
  await slider.press("End");
  await expect(page.getByLabel("Height", { exact: true })).toHaveValue("2200");
  await expect(page1(page)).toHaveAttribute("alt", /800 × 280 × 2200 mm/);
});

test("a size that is not allowed becomes the nearest one that is", async ({ page }) => {
  const width = page.getByLabel("Width", { exact: true });
  await width.fill("5000");
  await width.press("Enter");
  await expect(width).toHaveValue("1200");
  await width.fill("wide");
  await width.press("Enter");
  await expect(width).toHaveValue("1200");
});

test("step through the manual in 3D and on paper", async ({ page }) => {
  const current = page.locator("img.page.current");
  await expect(page.getByRole("button", { name: "Back" })).toBeDisabled();
  await page.getByRole("button", { name: "Next" }).click();
  await expect(current).toHaveAttribute("alt", /Parts/i);
  await page.getByRole("button", { name: "Next" }).click();
  await expect(current).toHaveAttribute("alt", /Step 1:/);
  await page.getByRole("button", { name: "9", exact: true }).click();
  await expect(current).toHaveAttribute("alt", /Step 9:/);
  await expect(page.getByRole("button", { name: "Next" })).toBeDisabled();
  await expect(page.locator("canvas")).toHaveAttribute("data-frames", /^[1-9]/);
  const before = Number(await page.locator("canvas").getAttribute("data-frames"));
  await page.getByRole("button", { name: "Show again" }).click();
  await expect
    .poll(async () => Number(await page.locator("canvas").getAttribute("data-frames")))
    .toBeGreaterThan(before + 3);
});

test("an impossible design says so and offers no manual", async ({ page }) => {
  await page.getByLabel("Design").selectOption("dowelled-table");
  await expect(status(page)).toContainText("This cannot be assembled");
  await page.getByText("Leg, front left", { exact: true }).click();
  await expect(page.getByText(/^from above: stopped by Dowel/).first()).toBeVisible();
  await expect(page.getByRole("button", { name: "Print" })).toBeDisabled();
  await expect(page.locator("img.page")).toHaveCount(0);
});

test("open a design from a file and see its mistakes", async ({ page }) => {
  const file = (text: string) => ({
    name: "mine.json",
    mimeType: "application/json",
    buffer: Buffer.from(text),
  });
  const text = await (await page.request.get("/api/samples/bench")).text();
  const input = page.locator("input[type=file]");
  await input.setInputFiles(file(text.replace("Hallway bench", "My <b>bench</b>")));
  await expect(page.getByRole("heading", { name: "My <b>bench</b>" })).toBeVisible();
  await expect(status(page)).toContainText("It can be assembled");

  await input.setInputFiles(file(text.replace('"units"', '"unit"')));
  await expect(status(page)).toContainText("This design has a problem");
  await expect(status(page)).toContainText("line ");
  await expect(page.getByRole("button", { name: "Print" })).toBeDisabled();
});

test("sizes that do not fit together can be changed back", async ({ page }) => {
  // With the largest gap, nothing is left of the second board.
  const design = {
    format: "hexkey-design/1",
    name: "Two boards",
    description: "",
    units: "0.1 mm",
    parameters: [{ id: "gap", label: "Gap", value: 0, min: 0, max: 100, step: 10 }],
    sizes: [],
    panels: [
      { id: "a", name: "A", at: [0, 0, 0], size: [1000, 1000, 180] },
      { id: "b", name: "B", at: [0, 0, 180], size: ["100 - gap", 1000, 180] },
    ],
    hardware: [],
  };
  await page.locator("input[type=file]").setInputFiles({
    name: "two.json",
    mimeType: "application/json",
    buffer: Buffer.from(JSON.stringify(design)),
  });
  await expect(status(page)).toContainText("It can be assembled");
  await page.getByLabel("Gap slider").press("End");
  await expect(status(page)).toContainText("This design has a problem");
  await page.getByLabel("Gap slider").press("Home");
  await expect(status(page)).toContainText("It can be assembled");
});
