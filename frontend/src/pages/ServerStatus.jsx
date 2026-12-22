import { getStats } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Card from '../components/Card.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import Spinner from '../components/Spinner.jsx';

// Phase 6 shell: expose only status reported by the server and measured by the client.
export default function ServerStatus() {
  const { data, error, loading, lastUpdated } = usePolling(getStats, 3);
  return <><div className="page-heading"><div><p className="eyebrow">SYSTEM</p><h1>Server Status</h1><p className="page-subtitle">Connection details reported by Mini Redis.</p></div></div>
    <OfflineBanner error={error} /><Card title="Connection">{loading && !data ? <Spinner label="Checking backend" /> : <div className="status-details">
      <div><span>State</span><strong>{data?.status ?? 'Unavailable'}</strong></div>
      {data && <><div><span>TCP port</span><strong>{data.tcpPort}</strong></div><div><span>HTTP port</span><strong>{data.httpPort}</strong></div><div><span>Response latency</span><strong>{data.latencyMs} ms</strong></div><div><span>Data file</span><strong className="path-value">{data.dataFile}</strong></div></>}
      {lastUpdated && <div><span>Last checked</span><strong>{lastUpdated.toLocaleTimeString()}</strong></div>}
    </div>}</Card></>;
}
