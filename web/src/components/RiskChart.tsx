import { useState } from "react";
import type { Txn } from "../api";
import { rupees } from "../format";

const WIDTH = 900, HEIGHT = 190, LEFT = 30, TOP = 8, BOTTOM = 8;
const y = (risk: number) => TOP + (1 - risk / 100) * (HEIGHT - TOP - BOTTOM);

/** One stem per payment, oldest on the left, against the two decision thresholds. */
export function RiskChart({ items, selected, onSelect }: {
  items: Txn[]; selected: number | null; onSelect: (id: number) => void;
}) {
  const [hover, setHover] = useState<number | null>(null);
  const ordered = [...items].reverse();
  const step = (WIDTH - LEFT) / Math.max(ordered.length, 40);
  const shown = hover === null ? null : ordered[hover];

  return (
    <div className="chart">
      <svg viewBox={`0 0 ${WIDTH} ${HEIGHT}`} role="img" aria-label="Risk score of recent payments">
        {[0, 50, 80, 100].map((level) => (
          <g key={level}>
            <line x1={LEFT} x2={WIDTH} y1={y(level)} y2={y(level)} className={level === 50 || level === 80 ? "threshold" : "grid"} />
            <text x={LEFT - 6} y={y(level) + 4} textAnchor="end">{level}</text>
          </g>
        ))}
        {ordered.map((t, i) => {
          const x = LEFT + step * i + step / 2;
          return (
            <g key={t.id} className={`stem ${t.decision.toLowerCase()} ${t.id === selected ? "selected" : ""}`}
              onMouseEnter={() => setHover(i)} onMouseLeave={() => setHover(null)} onClick={() => onSelect(t.id)}>
              <rect x={x - step / 2} y={0} width={step} height={HEIGHT} className="hit" />
              <line x1={x} x2={x} y1={y(0)} y2={y(t.final_risk)} />
              <circle cx={x} cy={y(t.final_risk)} r={4.5} />
            </g>
          );
        })}
      </svg>
      {shown && (
        <div className="tooltip" style={{ left: `${((LEFT + step * hover! + step / 2) / WIDTH) * 100}%` }}>
          <strong>{rupees(shown.amount)}</strong> · user #{shown.user_id}<br />risk {shown.final_risk} · {shown.decision}
        </div>
      )}
      <div className="legend">
        <span className="allow">✓ Allow</span><span className="challenge">! Challenge (50+)</span><span className="block">✕ Block (80+)</span>
      </div>
    </div>
  );
}
