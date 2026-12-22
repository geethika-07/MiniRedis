import { getStats } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Card from '../components/Card.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import Spinner from '../components/Spinner.jsx';

// Phase 6 shell only; the interactive command terminal arrives in Phase 7.
export default function Commands() {
  const { data, error, loading } = usePolling(getStats, 3);
  return <><div className="page-heading"><div><p className="eyebrow">TOOLS</p><h1>Commands</h1><p className="page-subtitle">Run Mini Redis commands against the live backend.</p></div></div>
    <OfflineBanner error={error} /><Card title="Backend state">{loading && !data ? <Spinner label="Checking backend" /> : <p className="muted">{data?.status === 'online' && !error ? 'Backend online and ready for commands' : 'Backend offline'}</p>}</Card></>;
}
