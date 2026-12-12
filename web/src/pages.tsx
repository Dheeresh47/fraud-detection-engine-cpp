import { useEffect, useState } from "react";
import { api, type ModelInfo, type Scores, type Stats } from "./api";
import { Empty, ErrorBanner, Panel, TxnTable, useData } from "./components/common";
import { DetailPanel } from "./components/DetailPanel";
import { NetworkGraph } from "./components/NetworkGraph";
import { RiskChart } from "./components/RiskChart";
import { percent, rupees, words } from "./format";

export interface PageProps { version: number; refresh: () => void }

function Kpi({ label, value, hint, tone = "" }: { label: string; value: string; hint: string; tone?: string }) {
  return (
    <div className={`kpi ${tone}`}>
      <span>{label}</span>
      <strong>{value}</strong>
      <small>{hint}</small>
    </div>
  );
}

function Kpis({ stats }: { stats: Stats }) {
  const flagged = stats.challenged + stats.blocked;
  return (
    <div className="kpis">
      <Kpi label="Payments scored" value={stats.total.toLocaleString("en-IN")} hint={`${stats.allowed} allowed`} />
      <Kpi label="Flagged" value={stats.total ? percent(flagged / stats.total) : "0%"}
        hint={`${stats.challenged} challenged · ${stats.blocked} blocked`} tone="challenge" />
      <Kpi label="Value blocked" value={rupees(stats.blocked_amount)} hint={`${stats.blocked} payments stopped`} tone="block" />
      <Kpi label="Engine time" value={`${stats.avg_latency_us.toFixed(1)} µs`} hint="average per payment" />
    </div>
  );
}

export function Monitor({ version, refresh }: PageProps) {
  const stats = useData(api.stats, version);
  const recent = useData(() => api.recent(80), version);
  const [selected, setSelected] = useState<number | null>(null);
  const items = recent.data?.items ?? [];
  const current = selected ?? items.find((t) => t.decision !== "ALLOW")?.id ?? items[0]?.id ?? null;

  return (
    <>
      <ErrorBanner message={stats.error || recent.error} />
      {stats.data && <Kpis stats={stats.data} />}
      {recent.data && items.length === 0 && (
        <Empty title="No payments yet">Use the simulation buttons above to send some traffic or stage an attack.</Empty>
      )}
      {items.length > 0 && (
        <div className="split">
          <div className="stack">
            <Panel title="Risk over time" note={`last ${items.length} payments`}>
              <RiskChart items={items} selected={current} onSelect={setSelected} />
            </Panel>
            <Panel title="Payment stream" note="newest first · select a row to investigate">
              <TxnTable items={items} selected={current} onSelect={setSelected} />
            </Panel>
            {stats.data && stats.data.signals.length > 0 && (
              <Panel title="Why payments are being flagged" note="times each reason appeared">
                <ul className="rank">
                  {stats.data.signals.map((s) => (
                    <li key={s.code}>
                      <span>{s.label}</span>
                      <div className="track"><div className="fill model" style={{ width: `${(s.count / stats.data!.signals[0]!.count) * 100}%` }} /></div>
                      <strong>{s.count}</strong>
                    </li>
                  ))}
                </ul>
              </Panel>
            )}
          </div>
          {current !== null && <DetailPanel id={current} onChanged={refresh} />}
        </div>
      )}
    </>
  );
}

export function Cases({ version, refresh }: PageProps) {
  const cases = useData(api.cases, version);
  const stats = useData(api.stats, version);
  const [selected, setSelected] = useState<number | null>(null);
  const items = cases.data?.items ?? [];
  // Once a case is decided it leaves the queue, so the next one is picked up automatically.
  const current = items.some((t) => t.id === selected) ? selected : items[0]?.id ?? null;

  useEffect(() => {
    const move = (event: KeyboardEvent) => {
      if ((event.target as HTMLElement).closest("textarea, input")) return;
      const step = event.key === "j" ? 1 : event.key === "k" ? -1 : 0;
      const next = items[items.findIndex((t) => t.id === current) + step];
      if (step && next) setSelected(next.id);
    };
    window.addEventListener("keydown", move);
    return () => window.removeEventListener("keydown", move);
  }, [items, current]);

  return (
    <>
      <ErrorBanner message={cases.error} />
      {cases.data && items.length === 0 ? (
        <Empty title="The queue is clear">
          Nothing is waiting for review. {stats.data ? `${stats.data.confirmed_fraud} confirmed fraud, ${stats.data.confirmed_legit} marked legitimate so far.` : ""}
        </Empty>
      ) : items.length > 0 && (
        <div className="split">
          <Panel title={`Waiting for review (${items.length})`} note="highest risk first · J / K to move">
            <TxnTable items={items} selected={current} onSelect={setSelected} />
          </Panel>
          {current !== null && <DetailPanel id={current} onChanged={refresh} />}
        </div>
      )}
    </>
  );
}

export function Network({ version }: PageProps) {
  const graph = useData(api.graph, version);
  return (
    <>
      <ErrorBanner message={graph.error} />
      <p className="lead">Accounts linked by a shared device. A ring of unrelated accounts paying from one phone is a classic money-mule pattern.</p>
      {graph.data && (graph.data.nodes.length === 0
        ? <Empty title="No shared devices">Run the “Mule ring” simulation to see one.</Empty>
        : <NetworkGraph graph={graph.data} />)}
    </>
  );
}

function Compare({ label, rules, model, lowerIsBetter = false }: {
  label: string; rules: number; model: number; lowerIsBetter?: boolean;
}) {
  return (
    <div className="compare">
      <h3>{label}{lowerIsBetter && <small> (lower is better)</small>}</h3>
      {([["Rules", rules, "rules"], ["Model", model, "model"]] as const).map(([name, value, tone]) => (
        <div key={name} className="compare-row">
          <span>{name}</span>
          <div className="track"><div className={`fill ${tone}`} style={{ width: `${value * 100}%` }} /></div>
          <strong>{percent(value)}</strong>
        </div>
      ))}
    </div>
  );
}

function Confusion({ title, scores }: { title: string; scores: Scores }) {
  return (
    <table className="confusion">
      <caption>{title}</caption>
      <thead><tr><td /><th>Flagged</th><th>Passed</th></tr></thead>
      <tbody>
        <tr><th>Fraud</th><td className="good">{scores.true_positive}</td><td className="bad">{scores.false_negative}</td></tr>
        <tr><th>Honest</th><td className="bad">{scores.false_positive}</td><td className="good">{scores.true_negative}</td></tr>
      </tbody>
    </table>
  );
}

function Weights({ weights }: { weights: ModelInfo["weights"] }) {
  const largest = Math.max(...weights.map((w) => Math.abs(w.weight)), 1);
  return (
    <ul className="weights">
      {[...weights].sort((a, b) => Math.abs(b.weight) - Math.abs(a.weight)).map((w) => (
        <li key={w.feature}>
          <span>{words(w.feature)}</span>
          <div className="axis">
            <div className={w.weight < 0 ? "negative" : "positive"} style={{ width: `${(Math.abs(w.weight) / largest) * 50}%` }} />
          </div>
          <strong>{w.weight > 0 ? "+" : ""}{w.weight.toFixed(2)}</strong>
        </li>
      ))}
    </ul>
  );
}

export function Model({ version }: PageProps) {
  const { data, error } = useData(api.model, version);
  const metrics = data?.metrics;
  return (
    <>
      <ErrorBanner message={error} />
      {data && !metrics && <Empty title="No measurements yet">Run <code>python ml/train.py</code> to train and measure the model.</Empty>}
      {data && metrics && (
        <>
          <p className="lead">
            Measured on {metrics.test_payments.toLocaleString("en-IN")} <strong>synthetic</strong> payments the model never saw,
            {" "}{metrics.test_fraud_payments} of them fraud. Real bank data would give different numbers.
          </p>
          <div className="grid2">
            <Panel title="Rules vs. model">
              <Compare label="Precision: flagged payments that really were fraud" rules={metrics.rules.precision} model={metrics.model.precision} />
              <Compare label="Recall: fraud that was caught" rules={metrics.rules.recall} model={metrics.model.recall} />
              <Compare label="Honest payments flagged" rules={metrics.rules.false_positive_rate} model={metrics.model.false_positive_rate} lowerIsBetter />
              {Object.keys(metrics.model.recall_by_scenario).map((name) => (
                <Compare key={name} label={`Recall on ${words(name)}`}
                  rules={metrics.rules.recall_by_scenario[name] ?? 0} model={metrics.model.recall_by_scenario[name] ?? 0} />
              ))}
            </Panel>
            <div className="stack">
              <Panel title="Where each one is right and wrong">
                <div className="confusions">
                  <Confusion title="Rules" scores={metrics.rules} />
                  <Confusion title="Model" scores={metrics.model} />
                </div>
              </Panel>
              <Panel title="What the model weighs" note="right raises risk, left lowers it">
                <Weights weights={data.weights} />
                <p className="dim">Logistic regression. The model runs in shadow: it is shown next to the rules but does not decide.</p>
              </Panel>
            </div>
          </div>
        </>
      )}
    </>
  );
}

export function RulesPage({ version }: PageProps) {
  const { data, error } = useData(api.rules, version);
  return (
    <>
      <ErrorBanner message={error} />
      {data && (
        <div className="grid2">
          <Panel title="Rules" note="points add up to the risk score">
            <table>
              <thead><tr><th>Rule</th><th className="num">Points</th></tr></thead>
              <tbody>
                {data.rules.map((r) => <tr key={r.code}><td>{r.label}<div className="mono dim">{r.code}</div></td><td className="num">+{r.points}</td></tr>)}
              </tbody>
            </table>
          </Panel>
          <Panel title="From score to decision">
            <div className="scale">
              <div className="allow" style={{ flex: data.challenge_at }}>Allow<small>below {data.challenge_at}</small></div>
              <div className="challenge" style={{ flex: data.block_at - data.challenge_at }}>Challenge<small>{data.challenge_at}–{data.block_at - 1}</small></div>
              <div className="block" style={{ flex: 100 - data.block_at }}>Block<small>{data.block_at}+</small></div>
            </div>
            <p>A user's risk carries over to their next payment at {percent(data.decay)} of its value. After {data.cooldown_seconds / 60} quiet minutes it fades further, by another factor of {data.cooldown_decay}.</p>
            <p>Only allowed payments update what the engine treats as normal for a user. A blocked device never becomes trusted on its own.</p>
          </Panel>
        </div>
      )}
    </>
  );
}
