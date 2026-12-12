import { cleanup, fireEvent, render, screen, waitFor } from "@testing-library/react";
import { afterEach, describe, expect, it, vi } from "vitest";
import type { Txn } from "./api";
import { App } from "./App";
import { DetailPanel } from "./components/DetailPanel";
import { layoutGraph } from "./components/NetworkGraph";
import { rupees } from "./format";

const txn: Txn = {
  id: 7,
  user_id: 101,
  device_id: "evil",
  ip: "6.6.6.6",
  amount: 150000,
  timestamp: 1_700_000_000,
  rule_risk: 70,
  model_risk: 91,
  final_risk: 85,
  decision: "BLOCK",
  signals: [
    { code: "ABSOLUTE_LIMIT", label: "Amount is over the limit", points: 50 },
    { code: "NEW_DEVICE", label: "Device not seen for this user", points: 20 },
  ],
  latency_us: 3.2,
  scenario: "",
  review: null,
};

function stubApi(routes: Record<string, unknown>) {
  const fetch = vi.fn(async (url: string, init?: RequestInit) => {
    const path = url.split("?")[0]!;
    const body = routes[`${init?.method ?? "GET"} ${path}`];
    return new Response(JSON.stringify(body ?? { error: "Not found" }), { status: body ? 200 : 404 });
  });
  vi.stubGlobal("fetch", fetch);
  return fetch;
}

afterEach(() => {
  cleanup();
  vi.unstubAllGlobals();
  window.location.hash = "";
});

describe("rupees", () => {
  it("groups digits the Indian way", () => expect(rupees(150000)).toBe("₹1,50,000"));
});

describe("DetailPanel", () => {
  it("shows every reason with its points", async () => {
    stubApi({ "GET /api/transactions/7": { ...txn, history: [] } });
    render(<DetailPanel id={7} onChanged={() => {}} />);
    expect(await screen.findByText("Amount is over the limit")).toBeTruthy();
    expect(screen.getByText("+50")).toBeTruthy();
    expect(screen.getByText("+20")).toBeTruthy();
    expect(screen.getByText("BLOCK")).toBeTruthy();
  });

  it("sends the analyst's verdict with the note", async () => {
    const fetch = stubApi({ "GET /api/transactions/7": { ...txn, history: [] }, "POST /api/transactions/7/review": txn });
    const changed = vi.fn();
    render(<DetailPanel id={7} onChanged={changed} />);
    fireEvent.change(await screen.findByLabelText("Note"), { target: { value: "called the customer" } });
    fireEvent.click(screen.getByRole("button", { name: "Confirm fraud" }));
    await waitFor(() => expect(changed).toHaveBeenCalled());
    const post = fetch.mock.calls.find(([, init]) => init?.method === "POST")!;
    expect(JSON.parse(post[1]!.body as string)).toEqual({ verdict: "fraud", note: "called the customer" });
  });
});

describe("layoutGraph", () => {
  it("places every account around its shared device", () => {
    const placed = layoutGraph({
      nodes: [
        { id: "d:x", type: "device", label: "x" },
        { id: "u:1", type: "user", label: "1" },
        { id: "u:2", type: "user", label: "2" },
      ],
      edges: [
        { source: "u:1", target: "d:x", risk: 0, payments: 1, amount: 10 },
        { source: "u:2", target: "d:x", risk: 90, payments: 1, amount: 10 },
      ],
    });
    expect(placed.clusters).toHaveLength(1);
    expect(placed.clusters[0]!.users).toHaveLength(2);
    expect(placed.clusters[0]!.worstRisk).toBe(90);
  });
});

describe("App", () => {
  it("invites the user to run a simulation when there is no data", async () => {
    stubApi({
      "GET /api/stats": { total: 0, allowed: 0, challenged: 0, blocked: 0, blocked_amount: 0, avg_latency_us: 0, confirmed_fraud: 0, confirmed_legit: 0, signals: [] },
      "GET /api/transactions": { items: [] },
    });
    render(<App />);
    expect(await screen.findByText("No payments yet")).toBeTruthy();
  });

  it("says so when the server cannot be reached", async () => {
    vi.stubGlobal("fetch", vi.fn(async () => { throw new TypeError("offline"); }));
    render(<App />);
    expect((await screen.findByRole("alert")).textContent).toContain("Cannot reach the server");
  });
});
