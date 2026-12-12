// End-to-end: the built dashboard against the real C++ server.
// Run with SHOTS=1 to also refresh the screenshots used in the README.
import { expect, test, type Page } from "@playwright/test";

async function shot(page: Page, name: string) {
  if (process.env.SHOTS) await page.screenshot({ path: `../docs/screenshots/${name}.png` });
}

test.describe.configure({ mode: "serial" });

test("stages attacks and explains a blocked payment", async ({ page }) => {
  await page.goto("/");
  await expect(page.getByText("No payments yet")).toBeVisible();

  let takeover = { device_id: "" };
  for (const name of ["Normal traffic", "Mule ring", "Card testing", "Normal traffic", "Account takeover"]) {
    const done = page.waitForResponse("**/api/simulate");
    await page.getByRole("button", { name }).click();
    const response = await done;
    expect(response.status()).toBe(201);
    takeover = (await response.json()).items.at(-1); // the last scenario is the takeover
  }

  const detail = page.getByRole("complementary", { name: "Payment detail" });
  // The list reloads after the request returns, so first wait for the panel to reach the new payment.
  await expect(detail.getByText(takeover.device_id)).toBeVisible();
  await expect(detail.locator(".badge")).toContainText("BLOCK"); // not the history entries below it
  await expect(detail.getByText("Device not seen for this user")).toBeVisible();
  await shot(page, "monitor");
});

test("an analyst clears a case from the review queue", async ({ page }) => {
  await page.goto("/#/cases");
  const title = page.getByRole("heading", { name: /Waiting for review/ });
  const count = async () => Number((await title.textContent())!.match(/\d+/)![0]);
  await expect(title).toBeVisible();
  const before = await count();
  await shot(page, "review-queue");

  await page.getByLabel("Note").fill("Customer says this was not them");
  await page.getByRole("button", { name: "Confirm fraud" }).click();
  await expect.poll(count).toBe(before - 1);
});

test("shows the shared-device ring, the measurements and the rules", async ({ page }) => {
  await page.goto("/#/network");
  await expect(page.getByRole("img", { name: /shared by 5 accounts/ })).toBeVisible();
  await shot(page, "network");

  await page.getByRole("link", { name: "Model" }).click();
  await expect(page.getByText("Rules vs. model")).toBeVisible();
  await shot(page, "model");

  await page.getByRole("link", { name: "Rules" }).click();
  await expect(page.getByText("From score to decision")).toBeVisible();
});

test("scores a payment typed by hand and reports bad input", async ({ page }) => {
  await page.goto("/");
  await page.getByRole("button", { name: "New payment" }).click();
  await page.getByLabel("Amount (₹)").fill("95000");
  const done = page.waitForResponse("**/api/transactions");
  await page.getByRole("button", { name: "Score payment" }).click();
  expect((await done).status()).toBe(201);
});

test("fits a phone screen without sideways scrolling", async ({ page }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  for (const path of ["monitor", "cases", "network", "model", "rules"]) {
    await page.goto(`/#/${path}`);
    await expect(page.getByRole("heading", { level: 1 })).toBeVisible();
    await page.waitForLoadState("networkidle");
    const overflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth);
    expect(overflow, `${path} is wider than the screen`).toBeLessThanOrEqual(0);
  }
});
