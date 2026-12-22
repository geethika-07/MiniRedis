import { useEffect, useState } from 'react';
import { getStats } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Badge from '../components/Badge.jsx';
import Button from '../components/Button.jsx';
import Card from '../components/Card.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import Spinner from '../components/Spinner.jsx';
import { formatUptime, pushSample } from '../utils/format.js';

const POLL_SECONDS = 3;
const LATENCY_WINDOW = 30;

// Server Status: connection state, measured latency, ports, data file.
// Latency is measured in the browser around each real /api/stats request.
export default function ServerStatus() {
  const { data, error, loading, lastUpdated, refresh } = usePolling(getStats, POLL_SECONDS);
  const [latencies, setLatencies] = useState([]);

  useEffect(() => {
    if (data && lastUpdated) setLatencies((list) => pushSample(list, data.latencyMs, LATENCY_WINDOW));
  }, [lastUpdated]); // eslint-disable-line react-hooks/exhaustive-deps

  const online = Boolean(data?.status === 'online' && !error);
  const min = latencies.length ? Math.min(...latencies) : null;
  const max = latencies.length ? Math.max(...latencies) : null;
  const avg = latencies.length ? Math.round(latencies.reduce((a, b) => a + b, 0) / latencies.length) : null;
  const row = (label, value, mono = false) => (
    <div><span>{label}</span><strong className={mono ? 'path-value' : undefined}>{value ?? '—'}</strong></div>
  );

  return (
    <>
      <div className="page-heading">
        <div>
          <p className="eyebrow">SYSTEM</p>
          <h1>Server Status</h1>
          <p className="page-subtitle">Connection details reported by Mini Redis, checked every {POLL_SECONDS} seconds.</p>
        </div>
        <Button variant="secondary" onClick={refresh}>Check now</Button>
      </div>

      <OfflineBanner error={error} />

      {error && (
        <Card title="How to start the backend">
          <p className="muted">The dashboard cannot reach the API. Start the server from the project folder, then this page recovers automatically:</p>
          <pre className="code-block mono">{'cd backend\n.\\build\\mini_redis_server.exe'}</pre>
          <p className="muted">If it still fails, check that nothing else is using ports 6380 and 8080.</p>
        </Card>
      )}

      {loading && !data ? <Card><Spinner label="Checking backend" /></Card> : data && (
        <div className="status-grid">
          <Card title="Connection">
            <div className="status-details">
              <div><span>State</span><Badge tone={online ? 'success' : 'error'}>{online ? 'ONLINE' : 'OFFLINE (last known values)'}</Badge></div>
              {row('Last successful check', lastUpdated?.toLocaleTimeString())}
              {row('Response latency (latest)', `${data.latencyMs} ms`)}
              {row(`Latency min / avg / max (last ${latencies.length})`, `${min} / ${avg} / ${max} ms`)}
            </div>
          </Card>

          <Card title="Endpoints and storage">
            <div className="status-details">
              {row('TCP port', data.tcpPort)}
              {row('HTTP port', data.httpPort)}
              {row('Data file', data.dataFile, true)}
            </div>
          </Card>

          <Card title="Server counters">
            <div className="status-details">
              {row('Uptime', formatUptime(data.uptimeSeconds))}
              {row('Keys', data.keyCount)}
              {row('Commands executed', data.totalCommands)}
              {row('Active TCP clients', data.activeClients)}
            </div>
          </Card>
        </div>
      )}
    </>
  );
}
