import { getStats } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Card from '../components/Card.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import Spinner from '../components/Spinner.jsx';

// Phase 6 shell only; key browsing controls are part of Phase 7.
export default function KeyValueStore() {
  const { data, error, loading } = usePolling(getStats, 3);
  return <><div className="page-heading"><div><p className="eyebrow">DATA</p><h1>Key-Value Store</h1><p className="page-subtitle">Inspect the live in-memory key store.</p></div></div>
    <OfflineBanner error={error} /><Card title="Backend state">{loading && !data ? <Spinner label="Checking backend" /> : <p className="muted">{data?.status === 'online' && !error ? `Backend online · ${data.keyCount} keys reported` : 'Backend offline'}</p>}</Card></>;
}
