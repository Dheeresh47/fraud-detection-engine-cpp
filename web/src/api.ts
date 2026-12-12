// Types mirror the JSON built in src/server/service.cpp.
export type Verdict = "fraud" | "legit";
export type DecisionName = "ALLOW" | "CHALLENGE" | "BLOCK";

export interface Signal { code: string; label: string; points: number }

export interface Txn {
  id: number;
  user_id: number;
  device_id: string;
  ip: string;
  amount: number;
  timestamp: number;
  rule_risk: number;
  model_risk: number;
  final_risk: number;
  decision: DecisionName;
  signals: Signal[];
  latency_us: number;
  scenario: string;
  review: { verdict: Verdict; note: string; reviewed_at: number } | null;
}

export interface TxnDetail extends Txn { history: Txn[] }

export interface Stats {
  total: number;
  allowed: number;
  challenged: number;
  blocked: number;
  blocked_amount: number;
  avg_latency_us: number;
  confirmed_fraud: number;
  confirmed_legit: number;
  signals: { code: string; label: string; count: number }[];
}

export interface Graph {
  nodes: { id: string; type: "user" | "device"; label: string }[];
  edges: { source: string; target: string; risk: number; payments: number; amount: number }[];
}

export interface Scores {
  precision: number;
  recall: number;
  f1: number;
  false_positive_rate: number;
  true_positive: number;
  false_positive: number;
  false_negative: number;
  true_negative: number;
  recall_by_scenario: Record<string, number>;
}

export interface ModelInfo {
  trained: boolean;
  weights: { feature: string; weight: number }[];
  metrics: null | {
    test_payments: number;
    test_fraud_payments: number;
    threshold: number;
    rules: Scores;
    model: Scores & { roc_auc: number; average_precision: number };
  };
}

export interface Rules {
  rules: Signal[];
  challenge_at: number;
  block_at: number;
  decay: number;
  cooldown_decay: number;
  cooldown_seconds: number;
}

async function request<T>(path: string, body?: unknown): Promise<T> {
  let response: Response;
  try {
    response = await fetch(path, body === undefined ? undefined : {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body),
    });
  } catch {
    throw new Error("Cannot reach the server. Is fraud_server running?");
  }
  const data = await response.json().catch(() => null);
  if (!response.ok || data === null) throw new Error(data?.error ?? `Request failed (${response.status})`);
  return data as T;
}

export const api = {
  stats: () => request<Stats>("/api/stats"),
  recent: (limit = 80) => request<{ items: Txn[] }>(`/api/transactions?limit=${limit}`),
  transaction: (id: number) => request<TxnDetail>(`/api/transactions/${id}`),
  cases: () => request<{ items: Txn[] }>("/api/cases"),
  graph: () => request<Graph>("/api/graph"),
  model: () => request<ModelInfo>("/api/model"),
  rules: () => request<Rules>("/api/rules"),
  score: (payment: { user_id: number; device_id: string; ip: string; amount: number }) =>
    request<Txn>("/api/transactions", payment),
  review: (id: number, verdict: Verdict, note: string) =>
    request<Txn>(`/api/transactions/${id}/review`, { verdict, note }),
  simulate: (scenario: string) => request<{ items: Txn[] }>("/api/simulate", { scenario }),
  reset: () => request<{ ok: boolean }>("/api/reset", {}),
};
