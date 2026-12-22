import { useEffect, useRef, useState } from 'react';
import { getStats } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Card from '../components/Card.jsx';
import StatCard from '../components/StatCard.jsx';
import LineChart from '../components/LineChart.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import Spinner from '../components/Spinner.jsx';
import { formatUptime, pushSample } from '../utils/format.js';

const POLL_SECONDS = 2;
const MAX_SAMPLES = 60;

// Dashboard: stat cards plus live charts. Every number comes from /api/stats;
// charts are built from the samples collected while this page is open.
export default function Dashboard() {
  const { data, error, loading, lastUpdated } = usePolling(getStats, POLL_SECONDS);
  const [history, setHistory] = useState({ keys: [], rate: [], clients: [], latency: [] });
  const previous = useRef(null); // last (time, totalCommands) pair, used for commands/sec

  // Add one sample per successful poll.
  useEffect(() => {
    if (!data || !lastUpdated) return;
    const now = lastUpdated.getTime();
    let rate = null;
    if (previous.current) {
      const seconds = (now - previous.current.time) / 1000;
      const delta = data.totalCommands - previous.current.total;
      // delta < 0 means the server restarted and its counter reset: treat as 0.
      rate = seconds > 0 ? Math.max(0, delta) / seconds : 0;
    }
    previous.current = { time: now, total: data.totalCommands };
    setHistory((h) => ({
      keys: pushSample(h.keys, data.keyCount, MAX_SAMPLES),
      rate: rate === null ? h.rate : pushSample(h.rate, Math.round(rate * 10) / 10, MAX_SAMPLES),
      clients: pushSample(h.clients, data.activeClients, MAX_SAMPLES),
      latency: pushSample(h.latency, data.latencyMs, MAX_SAMPLES),
    }));
  }, [lastUpdated]); // eslint-disable-line react-hooks/exhaustive-deps

  const online = Boolean(data?.status === 'online' && !error);

  return (
    <>
      <div className="page-heading">
        <div>
          <p className="eyebrow">OVERVIEW</p>
          <h1>Dashboard</h1>
          <p className="page-subtitle">Live status from your Mini Redis server, refreshed every {POLL_SECONDS} seconds.</p>
        </div>
      </div>

      <OfflineBanner error={error} />

      {loading && !data ? (
        <Card><Spinner label="Connecting to backend" /></Card>
      ) : (
        <>
          <div className="stat-grid">
            <StatCard label="Server status" value={
              <span className="stat-status"><span className={`status-dot ${online ? 'online' : 'offline'}`} />{online ? 'Online' : 'Offline'}</span>
            } detail={online ? 'Responding to API calls' : 'Showing last known values'} />
            <StatCard label="Total keys" value={data?.keyCount} detail="Stored in memory" />
            <StatCard label="Commands executed" value={data?.totalCommands} detail="Since server start" />
            <StatCard label="Active TCP clients" value={data?.activeClients} detail={`Port ${data?.tcpPort ?? '—'}`} />
            <StatCard label="Uptime" value={formatUptime(data?.uptimeSeconds)} detail="Since server start" />
          </div>

          <div className="chart-grid">
            <LineChart title="Keys" values={history.keys} color="#47c58b" maxPoints={MAX_SAMPLES} />
            <LineChart title="Commands per second" values={history.rate} color="#ed6f8b" maxPoints={MAX_SAMPLES} />
            <LineChart title="Active clients" values={history.clients} color="#f0a03c" maxPoints={MAX_SAMPLES} />
            <LineChart title="API response latency" values={history.latency} color="#7ab8f5" unit=" ms" maxPoints={MAX_SAMPLES} />
          </div>
          <p className="muted chart-note">Charts show the last {MAX_SAMPLES} samples collected while this page is open.</p>
        </>
      )}
    </>
  );
}
