import { defineConfig, devices } from "@playwright/test";

// scripts/check.sh starts Hexkey on a free port and passes its address.
const address = process.env["HEXKEY_URL"];
if (!address) throw new Error("set HEXKEY_URL to a running Hexkey, see scripts/check.sh");

export default defineConfig({
  testDir: "e2e",
  timeout: 60_000,
  expect: { timeout: 15_000 },
  workers: 2,
  fullyParallel: true,
  reporter: "list",
  use: {
    ...devices["Desktop Chrome"],
    baseURL: address,
    viewport: { width: 1440, height: 900 },
    screenshot: "only-on-failure",
    launchOptions: {
      // The tests need WebGL also on computers without a graphics card.
      args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"],
      ...(process.env["HEXKEY_BROWSER"] ? { executablePath: process.env["HEXKEY_BROWSER"] } : {}),
    },
  },
});
