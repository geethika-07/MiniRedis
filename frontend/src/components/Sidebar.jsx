const items = [
  { id: 'dashboard', label: 'Dashboard', icon: '◫' },
  { id: 'keys', label: 'Key-Value Store', icon: '▤' },
  { id: 'commands', label: 'Commands', icon: '›_' },
  { id: 'status', label: 'Server Status', icon: '◉' },
];

// Navigation stays intentionally small and uses hash URLs without a router dependency.
export default function Sidebar({ page, online, onNavigate }) {
  return (
    <aside className="sidebar">
      <a className="brand" href="#/dashboard" onClick={() => onNavigate('dashboard')}>
        <span className="brand-mark">M</span><span>Mini Redis</span>
      </a>
      <div className="nav-caption">WORKSPACE</div>
      <nav aria-label="Main navigation">
        {items.map((item) => (
          <a key={item.id} href={`#/${item.id}`} className={`nav-link ${page === item.id ? 'active' : ''}`}
            aria-current={page === item.id ? 'page' : undefined} onClick={() => onNavigate(item.id)}>
            <span className="nav-icon" aria-hidden="true">{item.icon}</span><span>{item.label}</span>
          </a>
        ))}
      </nav>
      <div className="sidebar-status"><span className={`status-dot ${online ? 'online' : 'offline'}`} />
        <span>{online ? 'Backend online' : 'Backend offline'}</span>
      </div>
    </aside>
  );
}
