// A consistent surface for page sections.
export default function Card({ title, children, className = '' }) {
  return <section className={`card ${className}`}>{title && <h2 className="card-title">{title}</h2>}{children}</section>;
}
