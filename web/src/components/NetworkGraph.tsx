import type { Graph } from "../api";
import { rupees } from "../format";

export const CLUSTER = 300;

export interface Cluster {
  device: string;
  worstRisk: number;
  users: { user: string; x: number; y: number; risk: number; payments: number; amount: number }[];
}

/** One cluster per shared device, with its accounts spaced evenly around it. */
export function layoutGraph(graph: Graph): { clusters: Cluster[] } {
  const clusters = graph.nodes.filter((n) => n.type === "device").map((device) => {
    const edges = graph.edges.filter((e) => e.target === device.id);
    const users = edges.map((e, i) => {
      const angle = (i / edges.length) * 2 * Math.PI - Math.PI / 2;
      return {
        user: e.source.slice(2), risk: e.risk, payments: e.payments, amount: e.amount,
        x: CLUSTER / 2 + 100 * Math.cos(angle), y: CLUSTER / 2 + 100 * Math.sin(angle),
      };
    });
    return { device: device.label, worstRisk: Math.max(0, ...users.map((u) => u.risk)), users };
  });
  return { clusters: clusters.sort((a, b) => b.worstRisk - a.worstRisk) };
}

const tone = (risk: number) => (risk >= 80 ? "block" : risk >= 50 ? "challenge" : "allow");

export function NetworkGraph({ graph }: { graph: Graph }) {
  return (
    <div className="clusters">
      {layoutGraph(graph).clusters.map((cluster) => (
        <figure key={cluster.device} className="panel">
          <svg viewBox={`0 0 ${CLUSTER} ${CLUSTER}`} role="img"
            aria-label={`Device ${cluster.device} is shared by ${cluster.users.length} accounts`}>
            {cluster.users.map((u) => (
              <line key={u.user} x1={CLUSTER / 2} y1={CLUSTER / 2} x2={u.x} y2={u.y} className={`edge ${tone(u.risk)}`} />
            ))}
            <g className="device">
              <rect x={CLUSTER / 2 - 22} y={CLUSTER / 2 - 30} width={44} height={60} rx={8} />
              <line x1={CLUSTER / 2 - 7} x2={CLUSTER / 2 + 7} y1={CLUSTER / 2 + 21} y2={CLUSTER / 2 + 21} />
            </g>
            {cluster.users.map((u) => (
              <g key={u.user} className={`node ${tone(u.risk)}`}>
                <title>{`User ${u.user}: ${u.payments} payments, ${rupees(u.amount)}, highest risk ${u.risk}`}</title>
                <circle cx={u.x} cy={u.y} r={27} />
                <text x={u.x} y={u.y - 1}>#{u.user}</text>
                <text x={u.x} y={u.y + 13} className="sub">{u.risk}</text>
              </g>
            ))}
          </svg>
          <figcaption><span className="mono">{cluster.device}</span> · {cluster.users.length} accounts</figcaption>
        </figure>
      ))}
    </div>
  );
}
