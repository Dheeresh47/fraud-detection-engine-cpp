import { useEffect, useState } from "react";
import { api, type Verdict } from "../api";
import { rupees, when, words } from "../format";
import { Badge, ErrorBanner, useData } from "./common";

function Meter({ label, value, tone }: { label: string; value: number; tone: string }) {
  return (
    <div className="meter">
      <div><span>{label}</span><strong>{value}<small>/100</small></strong></div>
      <div className="track" role="meter" aria-label={label} aria-valuenow={value} aria-valuemin={0} aria-valuemax={100}>
        <div className={`fill ${tone}`} style={{ width: `${value}%` }} />
      </div>
    </div>
  );
}

/** Everything an analyst needs to judge one payment: the score, why, and what came before. */
export function DetailPanel({ id, onChanged }: { id: number; onChanged: () => void }) {
  const [local, setLocal] = useState(0);
  const { data, error } = useData(() => api.transaction(id), `${id}:${local}`);
  const [note, setNote] = useState("");
  const [failure, setFailure] = useState("");
  const [busy, setBusy] = useState(false);
  useEffect(() => { setNote(""); setFailure(""); }, [id]);

  if (!data || data.id !== id) return <aside className="panel detail"><ErrorBanner message={error} /></aside>;

  const review = async (verdict: Verdict) => {
    setBusy(true);
    try {
      await api.review(id, verdict, note);
      setLocal((n) => n + 1);
      onChanged();
    } catch (reason) {
      setFailure((reason as Error).message);
    } finally {
      setBusy(false);
    }
  };
  const tone = data.decision.toLowerCase();

  return (
    <aside className="panel detail" aria-label="Payment detail">
      <div className="detail-head">
        <div>
          <div className="big">{rupees(data.amount)}</div>
          <div className="dim">User #{data.user_id} · {when(data.timestamp)}</div>
        </div>
        <Badge decision={data.decision} />
      </div>
      <dl className="facts">
        <div><dt>Device</dt><dd className="mono">{data.device_id}</dd></div>
        <div><dt>IP address</dt><dd className="mono">{data.ip}</dd></div>
        <div><dt>Scored in</dt><dd className="mono">{data.latency_us.toFixed(1)} µs</dd></div>
      </dl>

      <Meter label="Rule risk (decides)" value={data.final_risk} tone={tone} />
      <Meter label="Model risk (shadow, advisory)" value={data.model_risk} tone="model" />

      <h3>Why this score</h3>
      {data.signals.length === 0 ? <p className="dim">No rule fired.</p> : (
        <ul className="signals">
          {data.signals.map((s) => (
            <li key={s.code}>
              <span className="points">+{s.points}</span>
              <span>{s.label}</span>
              <span className={`bar ${tone}`} style={{ width: `${Math.min(100, s.points)}%` }} aria-hidden="true" />
            </li>
          ))}
        </ul>
      )}

      {data.review ? (
        <div className={`verdict ${data.review.verdict}`}>
          <strong>{data.review.verdict === "fraud" ? "Confirmed fraud" : "Marked legitimate"}</strong> · {when(data.review.reviewed_at)}
          {data.review.note && <p>{data.review.note}</p>}
        </div>
      ) : data.decision !== "ALLOW" && (
        <div className="review">
          <label htmlFor="note">Note</label>
          <textarea id="note" rows={2} maxLength={500} value={note} onChange={(e) => setNote(e.target.value)}
            placeholder="What did you check?" />
          <div className="actions">
            <button className="danger" disabled={busy} onClick={() => review("fraud")}>Confirm fraud</button>
            <button disabled={busy} onClick={() => review("legit")}>Mark legitimate</button>
          </div>
          <p className="dim">The engine learns from this: a fraud device is flagged on every account; a legitimate one is trusted.</p>
        </div>
      )}
      <ErrorBanner message={failure} />

      {data.history.length > 0 && (
        <>
          <h3>Earlier payments by this user</h3>
          <ul className="history">
            {data.history.map((h) => (
              <li key={h.id}>
                <span className="dim">{when(h.timestamp)}</span>
                <span className="num">{rupees(h.amount)}</span>
                <span className={`dot ${h.decision.toLowerCase()}`} title={words(h.decision.toLowerCase())}>{h.decision}</span>
              </li>
            ))}
          </ul>
        </>
      )}
    </aside>
  );
}
