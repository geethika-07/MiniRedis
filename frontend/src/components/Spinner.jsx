// Text remains available to assistive technology while the CSS indicator spins.
export default function Spinner({ label = 'Loading' }) {
  return <span className="spinner-wrap"><span className="spinner" aria-hidden="true" /><span>{label}</span></span>;
}
