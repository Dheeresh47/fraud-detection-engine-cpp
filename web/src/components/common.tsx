import { useEffect, useState, type ReactNode } from "react";
import type { DecisionName, Txn } from "../api";
import { rupees, when } from "../format";

/** Loads data and reloads it whenever `version` changes. Old data stays on screen meanwhile. */
export function useData<T>(load: () => Promise<T>, version: unknown) {
  const [data, setData] = useState<T | null>(null);
  const [error, setError] = useState("");
  useEffect(() => {
    let current = true;
    load().then(
      (value) => { if (current) { setData(value); setError(""); } },
      (reason: Error) => { if (current) setError(reason.message); },
    );
    return () => { current = false; };
    // `load` is recreated on every render, so `version` is what decides when to reload.
  }, [version]);
  return { data, error };
}

export function ErrorBanner({ message }: { message: string }) {
  return message ? <div className="error" role="alert">{message}</div> : null;
}

export function Panel({ title, note, children, className = "" }: {
  title: string; note?: ReactNode; children: ReactNode; className?: string;
}) {
  return (
    <section className={`panel ${className}`}>
      <header><h2>{title}</h2>{note && <span className="note">{note}</span>}</header>
      {children}
    </section>
  );
}

const ICON: Record<DecisionName, string> = { ALLOW: "✓", CHALLENGE: "!", BLOCK: "✕" };

/** Status is shown with an icon and a word, never by colour alone. */
export function Badge({ decision }: { decision: DecisionName }) {
  return <span className={`badge ${decision.toLowerCase()}`}><i aria-hidden="true">{ICON[decision]}</i>{decision}</span>;
}

export function Empty({ title, children }: { title: string; children?: ReactNode }) {
  return <div className="empty"><strong>{title}</strong><p>{children}</p></div>;
}

export function TxnTable({ items, selected, onSelect }: {
  items: Txn[]; selected: number | null; onSelect: (id: number) => void;
}) {
  return (
    <div className="scroll">
      <table className="txns">
        <thead>
          <tr><th>Time</th><th>User</th><th>Device</th><th className="num">Amount</th><th className="num">Risk</th><th>Decision</th></tr>
        </thead>
        <tbody>
          {items.map((t) => (
            <tr key={t.id} className={t.id === selected ? "selected" : ""} onClick={() => onSelect(t.id)}>
              <td>{when(t.timestamp)}</td>
              <td><button className="link" onClick={() => onSelect(t.id)} aria-label={`Open payment ${t.id}`}>#{t.user_id}</button></td>
              <td className="mono dim">{t.device_id}</td>
              <td className="num">{rupees(t.amount)}</td>
              <td className="num">{t.final_risk}</td>
              <td><Badge decision={t.decision} /></td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}
