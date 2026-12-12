import { useEffect, useState, type FormEvent } from "react";
import { api } from "./api";
import { ErrorBanner } from "./components/common";
import { Cases, Model, Monitor, Network, RulesPage } from "./pages";

const PAGES = [
  { path: "monitor", title: "Live monitor", icon: "M3 12h4l3 8 4-16 3 8h4", Page: Monitor },
  { path: "cases", title: "Review queue", icon: "M9 6h11M9 12h11M9 18h11M4 6h.01M4 12h.01M4 18h.01", Page: Cases },
  { path: "network", title: "Device network", icon: "M12 8a3 3 0 100-6 3 3 0 000 6zM5 22a3 3 0 100-6 3 3 0 000 6zm14 0a3 3 0 100-6 3 3 0 000 6zM11 8l-5 8m7-8l5 8", Page: Network },
  { path: "model", title: "Model", icon: "M4 20V10m6 10V4m6 16v-7m4 7H3", Page: Model },
  { path: "rules", title: "Rules", icon: "M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z", Page: RulesPage },
];

const SCENARIOS = [
  ["normal", "Normal traffic"],
  ["account_takeover", "Account takeover"],
  ["card_testing", "Card testing"],
  ["mule_ring", "Mule ring"],
] as const;

function PaymentForm({ onDone, onError }: { onDone: () => void; onError: (message: string) => void }) {
  const [fields, setFields] = useState({ user_id: "101", device_id: "android-7f2a", ip: "192.168.1.10", amount: "5000" });
  const submit = async (event: FormEvent) => {
    event.preventDefault();
    try {
      await api.score({ user_id: Number(fields.user_id), device_id: fields.device_id, ip: fields.ip, amount: Number(fields.amount) });
      onDone();
    } catch (reason) {
      onError((reason as Error).message);
    }
  };
  const input = (key: keyof typeof fields, label: string, type = "text") => (
    <label>{label}
      <input required type={type} min={1} step={1} maxLength={64} value={fields[key]}
        onChange={(e) => setFields({ ...fields, [key]: e.target.value })} />
    </label>
  );
  return (
    <form className="panel payment-form" onSubmit={submit}>
      {input("user_id", "User ID", "number")}
      {input("device_id", "Device")}
      {input("ip", "IP address")}
      {input("amount", "Amount (₹)", "number")}
      <button className="primary">Score payment</button>
    </form>
  );
}

const pageFromHash = () => PAGES.find((p) => `#/${p.path}` === window.location.hash) ?? PAGES[0]!;

export function App() {
  const [page, setPage] = useState(pageFromHash);
  const [version, setVersion] = useState(0);
  const [live, setLive] = useState(false);
  const [form, setForm] = useState(false);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState("");
  const refresh = () => setVersion((v) => v + 1);

  useEffect(() => {
    const change = () => setPage(pageFromHash());
    window.addEventListener("hashchange", change);
    return () => window.removeEventListener("hashchange", change);
  }, []);

  const run = async (work: () => Promise<unknown>) => {
    setBusy(true);
    setError("");
    try {
      await work();
      refresh();
    } catch (reason) {
      setError((reason as Error).message);
    } finally {
      setBusy(false);
    }
  };

  // Live traffic: mostly honest customers, with an attack mixed in now and then.
  useEffect(() => {
    if (!live) return;
    const timer = setInterval(() => {
      const pick = Math.random() < 0.75 ? "normal" : SCENARIOS[1 + Math.floor(Math.random() * 3)]![0];
      api.simulate(pick).then(refresh, (reason: Error) => { setError(reason.message); setLive(false); });
    }, 3000);
    return () => clearInterval(timer);
  }, [live]);

  return (
    <div className="shell">
      <nav aria-label="Sections">
        <div className="brand">
          <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z" /><path d="M8.5 12l2.5 2.5 4.5-5" /></svg>
          <span>FraudGuard<small>risk console</small></span>
        </div>
        {PAGES.map((p) => (
          <a key={p.path} href={`#/${p.path}`} aria-current={p === page ? "page" : undefined}>
            <svg viewBox="0 0 24 24" aria-hidden="true"><path d={p.icon} /></svg>{p.title}
          </a>
        ))}
        <button className="reset" disabled={busy}
          onClick={() => { if (window.confirm("Delete every payment and review?")) { setLive(false); void run(api.reset); } }}>
          Reset data
        </button>
      </nav>
      <main>
        <header className="top">
          <h1>{page.title}</h1>
          <div className="toolbar" role="group" aria-label="Simulate traffic">
            <span className="dim">Simulate</span>
            {SCENARIOS.map(([id, label]) => (
              <button key={id} disabled={busy} onClick={() => run(() => api.simulate(id))}>{label}</button>
            ))}
            <button className={live ? "primary" : ""} aria-pressed={live} onClick={() => setLive(!live)}>
              <i className={live ? "pulse on" : "pulse"} aria-hidden="true" />Live
            </button>
            <button aria-expanded={form} onClick={() => setForm(!form)}>New payment</button>
          </div>
        </header>
        <ErrorBanner message={error} />
        {form && <PaymentForm onDone={() => { setError(""); refresh(); }} onError={setError} />}
        <page.Page version={version} refresh={refresh} />
      </main>
    </div>
  );
}
