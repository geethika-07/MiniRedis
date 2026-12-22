import Card from './Card.jsx';

// Render a single labeled metric without inventing a fallback value.
export default function StatCard({ label, value, detail }) {
  return <Card className="stat-card"><div className="stat-label">{label}</div><div className="stat-value">{value ?? '—'}</div>{detail && <div className="stat-detail">{detail}</div>}</Card>;
}
