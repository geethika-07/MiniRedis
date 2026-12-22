import { getStats } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Card from '../components/Card.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import Spinner from '../components/Spinner.jsx';

// Phase 6 shell: show live connection state while dashboard metrics arrive in Phase 7.
export default function Dashboard() {
  const { data, error, loading } = usePolling(getStats, 3);
  return <><div className="page-heading"><div><p className="eyebrow">OVERVIEW</p><h1>Dashboard</h1><p className="page-subtitle">Live status from your Mini Redis server.</p></div></div>
    <OfflineBanner error={error} />
    <Card title="Server connection"><div className="connection-state"><span className={`status-dot ${data?.status === 'online' && !error ? 'online' : 'offline'}`} />
      {loading && !data ? <Spinner label="Checking backend" /> : <strong>{data?.status === 'online' && !error ? 'Backend online' : 'Backend offline'}</strong>}</div>
      {data && <p className="muted">Server reports {data.keyCount} keys and {data.activeClients} active clients.</p>}
    </Card></>;
}
