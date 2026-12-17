# Frontend design brief

Reference screenshots are in docs/reference/ (tiny-rdm.png, redis-insight.png, phpcacheadmin.png).
Match their look and feel; copy layout ideas, not code.

- Dark developer-tool theme, plain CSS with variables, no UI libraries, no decorative animation.
- Left sidebar: Mini Redis, Dashboard, Key-Value Store, Commands, Server Status.
- Dashboard (tiny-rdm.png): header with server name and status badge, row of stat cards (uptime, clients, keys, commands), then a 2-column grid of small line charts drawn from REAL polled samples: keys, commands per second, clients. Only chart what the backend reports.
- Key-Value Store (redis-insight.png, phpcacheadmin.png): key table with columns Key, Type badge (always STRING), Value preview, TTL, Delete action; filter box above; sortable columns; clicking a row opens a detail panel on the right (full value, TTL, GET/DELETE/EXPIRE buttons). SET form and EXPIRE form as cards.
- Commands (redis-insight.png): terminal-style CLI with a prompt, colored responses, up/down history; may also appear as a collapsible bottom panel.
- Server Status: connection state, latency, ports, data file, offline error state.
- Every number comes from the real backend. No mock data. Show loading and error states.
