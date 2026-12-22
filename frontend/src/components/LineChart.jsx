import Card from './Card.jsx';

const WIDTH = 420;
const HEIGHT = 150;
const PAD = { left: 38, right: 10, top: 10, bottom: 14 };

// Round the largest value up to a "nice" axis maximum (1, 2, 5, 10, 20, 50 ...).
function niceMax(max) {
  if (max <= 0) return 1;
  const power = 10 ** Math.floor(Math.log10(max));
  const n = max / power;
  const step = n <= 1 ? 1 : n <= 2 ? 2 : n <= 5 ? 5 : 10;
  return step * power;
}

const label = (value) => (Number.isInteger(value) ? String(value) : value.toFixed(1));

// Plain SVG line chart. `values` are real polled samples, newest last.
// Samples are right-aligned so the line grows in from the right like a live monitor.
export default function LineChart({ title, values, color, unit = '', maxPoints = 60 }) {
  const innerW = WIDTH - PAD.left - PAD.right;
  const innerH = HEIGHT - PAD.top - PAD.bottom;
  const top = niceMax(Math.max(0, ...values));
  const x = (i) => PAD.left + ((maxPoints - values.length + i) / (maxPoints - 1)) * innerW;
  const y = (v) => PAD.top + innerH - (v / top) * innerH;
  const points = values.map((v, i) => `${x(i).toFixed(1)},${y(v).toFixed(1)}`).join(' ');
  const baseline = PAD.top + innerH;
  const latest = values.length ? values[values.length - 1] : null;

  return (
    <Card className="chart-card">
      <div className="chart-header">
        <span className="chart-title">{title}</span>
        <span className="chart-latest" style={{ color }}>{latest === null ? '—' : `${label(latest)}${unit}`}</span>
      </div>
      <svg className="chart-svg" viewBox={`0 0 ${WIDTH} ${HEIGHT}`} role="img" aria-label={`${title} over time`}>
        {[0, 0.5, 1].map((fraction) => (
          <g key={fraction}>
            <line className="chart-gridline" x1={PAD.left} x2={WIDTH - PAD.right} y1={y(top * fraction)} y2={y(top * fraction)} />
            <text className="chart-axis" x={PAD.left - 6} y={y(top * fraction) + 3} textAnchor="end">{label(top * fraction)}</text>
          </g>
        ))}
        {values.length > 1 && (
          <>
            <polygon points={`${x(0)},${baseline} ${points} ${x(values.length - 1)},${baseline}`} fill={color} opacity="0.14" />
            <polyline points={points} fill="none" stroke={color} strokeWidth="2" strokeLinejoin="round" />
          </>
        )}
        {values.length === 1 && <circle cx={x(0)} cy={y(values[0])} r="3" fill={color} />}
        {values.length === 0 && (
          <text className="chart-axis" x={WIDTH / 2} y={HEIGHT / 2} textAnchor="middle">Waiting for samples…</text>
        )}
      </svg>
    </Card>
  );
}
