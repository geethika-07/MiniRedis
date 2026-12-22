import { useEffect, useState } from 'react';
import { getStats } from './api/client.js';
import usePolling from './hooks/usePolling.js';
import Sidebar from './components/Sidebar.jsx';
import Dashboard from './pages/Dashboard.jsx';
import KeyValueStore from './pages/KeyValueStore.jsx';
import Commands from './pages/Commands.jsx';
import ServerStatus from './pages/ServerStatus.jsx';

const pages = { dashboard: Dashboard, keys: KeyValueStore, commands: Commands, status: ServerStatus };

// Resolve a small fixed set of pages from the hash and keep navigation links in sync.
export default function App() {
  const [page, setPage] = useState(() => readPage());
  const { data, error } = usePolling(getStats, 3);
  useEffect(() => {
    const update = () => setPage(readPage());
    window.addEventListener('hashchange', update);
    if (!window.location.hash) window.location.hash = '#/dashboard';
    return () => window.removeEventListener('hashchange', update);
  }, []);

  const Page = pages[page] || Dashboard;
  return <div className="app-shell">
    <Sidebar page={page} online={Boolean(data?.status === 'online' && !error)} onNavigate={setPage} />
    <main className="main-area"><header className="topbar"><div className="breadcrumb">Workspace <span>/</span> <strong>{pageLabel(page)}</strong></div>
      <div className="connection-label"><span className={`status-dot ${data?.status === 'online' && !error ? 'online' : 'offline'}`} />{data?.status === 'online' && !error ? 'Connected' : 'Disconnected'}</div>
    </header><div className="page-container"><Page /></div></main>
  </div>;
}

function readPage() {
  const requested = window.location.hash.replace(/^#\/?/, '').split('/')[0];
  return pages[requested] ? requested : 'dashboard';
}

function pageLabel(page) {
  return { dashboard: 'Dashboard', keys: 'Key-Value Store', commands: 'Commands', status: 'Server Status' }[page] || 'Dashboard';
}
