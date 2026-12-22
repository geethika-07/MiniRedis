import { useState } from 'react';
import { delKey, existsKey, expireKey, getKey, getKeys, setKey } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Badge from '../components/Badge.jsx';
import Button from '../components/Button.jsx';
import Card from '../components/Card.jsx';
import DataTable from '../components/DataTable.jsx';
import EmptyState from '../components/EmptyState.jsx';
import Message from '../components/Message.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import Spinner from '../components/Spinner.jsx';
import { asFlag, cleanError, displayValue, formatTtl } from '../utils/format.js';

// Key-Value Store: forms for SET / GET / DEL / EXISTS / EXPIRE and a live key table.
// All operations call the real backend; the table re-polls after every change.
export default function KeyValueStore() {
  const { data: keys, error, loading, refresh } = usePolling(getKeys, 2);
  const [notice, setNotice] = useState(null);      // { tone, text } banner for the last action
  const [busy, setBusy] = useState(false);          // disables buttons while a request runs
  const [filter, setFilter] = useState('');
  const [selectedKey, setSelectedKey] = useState(null);
  const [setForm, setSetForm] = useState({ key: '', value: '', ttl: '' });
  const [lookupKey, setLookupKey] = useState('');
  const [lookupValue, setLookupValue] = useState(null);
  const [expireForm, setExpireForm] = useState({ key: '', seconds: '' });
  const [detailSeconds, setDetailSeconds] = useState('');

  // Run one backend action, show its outcome, then refresh the table.
  async function perform(action, describe) {
    setBusy(true);
    setNotice(null);
    try {
      const result = await action();
      setNotice({ tone: 'success', text: describe(result) });
      refresh();
      return true;
    } catch (caught) {
      setNotice({ tone: 'error', text: cleanError(caught) });
      return false;
    } finally {
      setBusy(false);
    }
  }

  const submitSet = async (event) => {
    event.preventDefault();
    const ok = await perform(
      () => setKey(setForm.key, setForm.value, setForm.ttl),
      () => `SET ${setForm.key}: OK${setForm.ttl ? ` (expires in ${setForm.ttl}s)` : ''}`,
    );
    if (ok) setSetForm({ key: '', value: '', ttl: '' });
  };

  const lookupGet = async () => {
    setLookupValue(null);
    await perform(() => getKey(lookupKey), (value) => {
      setLookupValue(displayValue(value));
      return `GET ${lookupKey}: value returned`;
    });
  };

  const lookupExists = () => perform(() => existsKey(lookupKey), (result) => {
    const flag = asFlag(result);
    if (flag === null) return `EXISTS ${lookupKey}: server replied ${displayValue(result)}`;
    return `EXISTS ${lookupKey}: key ${flag ? 'exists' : 'does not exist'}`;
  });

  const deleteKey = (key) => perform(() => delKey(key), (result) => {
    if (key === selectedKey) setSelectedKey(null);
    const flag = asFlag(result);
    if (flag === null) return `DEL ${key}: server replied ${displayValue(result)}`;
    return flag ? `DEL ${key}: key deleted` : `DEL ${key}: key not found, nothing deleted`;
  });

  const submitExpire = async (event) => {
    event.preventDefault();
    const ok = await perform(
      () => expireKey(expireForm.key, expireForm.seconds),
      (result) => `EXPIRE ${expireForm.key}: ${displayValue(result)} (${expireForm.seconds}s)`,
    );
    if (ok) setExpireForm({ key: '', seconds: '' });
  };

  const submitDetailExpire = async (event) => {
    event.preventDefault();
    const ok = await perform(
      () => expireKey(selectedKey, detailSeconds),
      (result) => `EXPIRE ${selectedKey}: ${displayValue(result)} (${detailSeconds}s)`,
    );
    if (ok) setDetailSeconds('');
  };

  // Filter by key or value text.
  const needle = filter.trim().toLowerCase();
  const allRows = keys ?? [];
  const rows = needle
    ? allRows.filter((row) => row.key.toLowerCase().includes(needle) || String(row.value).toLowerCase().includes(needle))
    : allRows;
  const selected = allRows.find((row) => row.key === selectedKey) ?? null;

  const columns = [
    { key: 'key', label: 'Key', render: (row) => <span className="mono">{row.key}</span> },
    { key: 'type', label: 'Type', render: (row) => <Badge tone="string">{row.type.toUpperCase()}</Badge> },
    { key: 'value', label: 'Value', render: (row) => <span className="cell-value mono">{row.value}</span> },
    { key: 'remainingSeconds', label: 'TTL', render: (row) => formatTtl(row.remainingSeconds) },
    {
      key: 'actions', label: '', sortable: false,
      render: (row) => (
        <button
          className="row-delete"
          disabled={busy}
          onClick={(event) => { event.stopPropagation(); deleteKey(row.key); }}
          aria-label={`Delete ${row.key}`}
        >Delete</button>
      ),
    },
  ];

  return (
    <>
      <div className="page-heading">
        <div>
          <p className="eyebrow">DATA</p>
          <h1>Key-Value Store</h1>
          <p className="page-subtitle">Create, inspect, expire and delete keys on the live server.</p>
        </div>
      </div>

      <OfflineBanner error={error} />
      {notice && <div className="notice"><Message tone={notice.tone}>{notice.text}</Message></div>}

      <div className="form-grid">
        <Card title="SET key">
          <form className="stack" onSubmit={submitSet}>
            <label className="field"><span>Key</span>
              <input className="input mono" required value={setForm.key} onChange={(e) => setSetForm({ ...setForm, key: e.target.value })} placeholder="user:1" />
            </label>
            <label className="field"><span>Value</span>
              <input className="input mono" required value={setForm.value} onChange={(e) => setSetForm({ ...setForm, value: e.target.value })} placeholder="hello world" />
            </label>
            <label className="field"><span>Expire after (seconds, optional)</span>
              <input className="input" type="number" min="1" step="1" value={setForm.ttl} onChange={(e) => setSetForm({ ...setForm, ttl: e.target.value })} placeholder="no expiry" />
            </label>
            <Button type="submit" disabled={busy}>SET</Button>
          </form>
        </Card>

        <Card title="Lookup key">
          <div className="stack">
            <label className="field"><span>Key</span>
              <input className="input mono" value={lookupKey} onChange={(e) => setLookupKey(e.target.value)} placeholder="user:1" />
            </label>
            <div className="button-row">
              <Button variant="secondary" disabled={busy || !lookupKey} onClick={lookupGet}>GET</Button>
              <Button variant="secondary" disabled={busy || !lookupKey} onClick={lookupExists}>EXISTS</Button>
              <Button variant="danger" disabled={busy || !lookupKey} onClick={() => deleteKey(lookupKey)}>DELETE</Button>
            </div>
            {lookupValue !== null && (
              <div className="result-box"><span className="muted">Value</span><pre className="mono">{lookupValue}</pre></div>
            )}
          </div>
        </Card>

        <Card title="EXPIRE key">
          <form className="stack" onSubmit={submitExpire}>
            <label className="field"><span>Key</span>
              <input className="input mono" required value={expireForm.key} onChange={(e) => setExpireForm({ ...expireForm, key: e.target.value })} placeholder="user:1" />
            </label>
            <label className="field"><span>Seconds</span>
              <input className="input" type="number" min="1" step="1" required value={expireForm.seconds} onChange={(e) => setExpireForm({ ...expireForm, seconds: e.target.value })} placeholder="30" />
            </label>
            <Button type="submit" disabled={busy}>EXPIRE</Button>
          </form>
        </Card>
      </div>

      <Card title={`Keys${keys ? ` (${rows.length}${needle ? ` of ${allRows.length}` : ''})` : ''}`}>
        <div className="table-toolbar">
          <input className="input" type="search" value={filter} onChange={(e) => setFilter(e.target.value)} placeholder="Filter by key or value" aria-label="Filter keys" />
          <Button variant="secondary" onClick={refresh}>Refresh</Button>
        </div>

        {loading && !keys ? <Spinner label="Loading keys" /> : (
          <div className={`kv-layout ${selected ? 'has-detail' : ''}`}>
            <div>
              {rows.length === 0 ? (
                <EmptyState title={needle ? 'No keys match your filter' : 'No keys yet'}>
                  {needle ? 'Clear the filter to see all keys.' : 'Use the SET form above to create one.'}
                </EmptyState>
              ) : (
                <DataTable columns={columns} rows={rows} rowKey="key" selectedValue={selectedKey} onRowClick={(row) => setSelectedKey(row.key)} />
              )}
            </div>

            {selected && (
              <aside className="detail-panel" aria-label="Key details">
                <div className="detail-header">
                  <Badge tone="string">{selected.type.toUpperCase()}</Badge>
                  <strong className="mono detail-key">{selected.key}</strong>
                  <button className="icon-button" onClick={() => setSelectedKey(null)} aria-label="Close details">✕</button>
                </div>
                <div className="detail-meta"><span className="muted">TTL</span><span>{formatTtl(selected.remainingSeconds)}</span></div>
                <div className="detail-meta"><span className="muted">Length</span><span>{selected.value.length} chars</span></div>
                <div className="result-box"><span className="muted">Value</span><pre className="mono">{selected.value}</pre></div>
                <form className="inline-form" onSubmit={submitDetailExpire}>
                  <input className="input" type="number" min="1" step="1" required value={detailSeconds} onChange={(e) => setDetailSeconds(e.target.value)} placeholder="Expire in seconds" aria-label="Seconds until expiry" />
                  <Button type="submit" variant="secondary" disabled={busy}>EXPIRE</Button>
                </form>
                <Button variant="danger" disabled={busy} onClick={() => deleteKey(selected.key)}>Delete key</Button>
              </aside>
            )}
          </div>
        )}
      </Card>
    </>
  );
}
