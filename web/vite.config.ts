import react from "@vitejs/plugin-react";
import { defineConfig } from "vitest/config";

export default defineConfig({
  plugins: [react()],
  // Three.js is most of the size. The page is served from this computer.
  build: { chunkSizeWarningLimit: 1200 },
  server: { host: "127.0.0.1" },
  test: { include: ["src/**/*.test.{ts,tsx}"] },
});
