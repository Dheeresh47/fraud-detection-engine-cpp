import { defineConfig, devices } from "@playwright/test";
import { rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const PORT = 8123;
const database = join(tmpdir(), "fraud-e2e.db");
const binary = join("..", "build", process.platform === "win32" ? "fraud_server.exe" : "fraud_server");

// The config is also loaded by test workers; only the first load may clear the old database.
if (!process.env.TEST_WORKER_INDEX) {
  for (const suffix of ["", "-wal", "-shm"]) rmSync(database + suffix, { force: true });
}

export default defineConfig({
  testDir: "e2e",
  workers: 1,
  use: { baseURL: `http://localhost:${PORT}`, ...devices["Desktop Chrome"], viewport: { width: 1440, height: 900 } },
  // Needs both builds first: cmake --build build, and npm run build.
  webServer: {
    command: `"${binary}" --port ${PORT} --db "${database}" --web dist --metrics ../ml/metrics.json`,
    url: `http://localhost:${PORT}/api/health`,
  },
});
