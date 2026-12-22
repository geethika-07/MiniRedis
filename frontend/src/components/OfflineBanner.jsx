// Show the actual polling error when the API cannot be reached.
export default function OfflineBanner({ error }) {
  if (!error) return null;
  return <div className="offline-banner" role="alert"><span className="status-dot offline" />
    <div><strong>Backend unavailable</strong><p>{error.message}</p></div>
  </div>;
}
