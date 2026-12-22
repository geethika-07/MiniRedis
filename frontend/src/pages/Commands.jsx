import { useEffect, useRef, useState } from 'react';
import { getStats, runCommand } from '../api/client.js';
import usePolling from '../hooks/usePolling.js';
import Card from '../components/Card.jsx';
import OfflineBanner from '../components/OfflineBanner.jsx';
import { cleanError, displayValue } from '../utils/format.js';

const EXAMPLES = ['PING', 'SET greeting "hello world"', 'GET greeting', 'EXISTS greeting', 'EXPIRE greeting 30', 'DEL greeting'];
const HELP = [
  'Commands: PING | SET key value | GET key | DEL key | EXISTS key | EXPIRE key seconds',
  'Quote values that contain spaces: SET msg "hello world"',
  'Console shortcuts (handled in the browser): help, clear. Use ↑ / ↓ for history.',
].join('\n');

// Kept at module level so the session survives switching pages.
let sessionEntries = [];
let sessionHistory = [];
let nextId = 1;

// Server error replies start with ERR; thrown errors are always errors.
const looksLikeError = (text) => /^\s*(ERR|ERROR|\(error\))/i.test(text);

// Terminal-style console. Each line is sent to /api/command, which runs the same
// CommandHandler as the TCP server, so replies are identical to telnet/netcat.
export default function Commands() {
  const { error } = usePolling(getStats, 3);
  const [entries, setEntries] = useState(sessionEntries);
  const [input, setInput] = useState('');
  const [sending, setSending] = useState(false);
  const historyIndex = useRef(sessionHistory.length); // == length means "new line"
  const scroller = useRef(null);
  const inputRef = useRef(null);

  useEffect(() => { sessionEntries = entries; }, [entries]);
  useEffect(() => {
    if (scroller.current) scroller.current.scrollTop = scroller.current.scrollHeight;
  }, [entries]);

  const append = (entry) => setEntries((list) => [...list, { id: nextId++, ...entry }]);

  async function submit(event) {
    event.preventDefault();
    const command = input.trim();
    if (!command || sending) return;
    setInput('');
    if (sessionHistory[sessionHistory.length - 1] !== command) sessionHistory.push(command);
    historyIndex.current = sessionHistory.length;

    if (command.toLowerCase() === 'clear') { setEntries([]); return; }
    if (command.toLowerCase() === 'help') { append({ command, text: HELP, tone: 'info' }); return; }

    setSending(true);
    try {
      const text = displayValue(await runCommand(command));
      append({ command, text, tone: looksLikeError(text) ? 'error' : 'success' });
    } catch (caught) {
      append({ command, text: cleanError(caught), tone: 'error' });
    } finally {
      setSending(false);
      inputRef.current?.focus();
    }
  }

  // Up/Down arrows walk through previously entered commands.
  function onKeyDown(event) {
    if (event.key === 'ArrowUp') {
      event.preventDefault();
      if (historyIndex.current > 0) historyIndex.current -= 1;
      setInput(sessionHistory[historyIndex.current] ?? '');
    } else if (event.key === 'ArrowDown') {
      event.preventDefault();
      if (historyIndex.current < sessionHistory.length) historyIndex.current += 1;
      setInput(sessionHistory[historyIndex.current] ?? '');
    }
  }

  return (
    <>
      <div className="page-heading">
        <div>
          <p className="eyebrow">TOOLS</p>
          <h1>Commands</h1>
          <p className="page-subtitle">Run Mini Redis commands against the live backend.</p>
        </div>
      </div>

      <OfflineBanner error={error} />

      <Card className="terminal-card">
        <div className="terminal" ref={scroller} onClick={() => inputRef.current?.focus()}>
          {entries.length === 0 && <div className="term-line term-info">Type a command and press Enter. Type help for a list.</div>}
          {entries.map((entry) => (
            <div key={entry.id} className="term-entry">
              <div className="term-line"><span className="term-prompt">&gt;</span> {entry.command}</div>
              <pre className={`term-line term-${entry.tone}`}>{entry.text}</pre>
            </div>
          ))}
        </div>
        <form className="term-input" onSubmit={submit}>
          <span className="term-prompt">&gt;</span>
          <input
            ref={inputRef}
            className="term-field mono"
            value={input}
            onChange={(e) => setInput(e.target.value)}
            onKeyDown={onKeyDown}
            placeholder="PING"
            autoFocus
            autoComplete="off"
            spellCheck="false"
            aria-label="Command"
          />
          <button className="button button-primary" type="submit" disabled={sending || !input.trim()}>{sending ? 'Running…' : 'Run'}</button>
        </form>
      </Card>

      <Card title="Examples (click to fill the input)">
        <div className="chip-row">
          {EXAMPLES.map((example) => (
            <button key={example} className="chip mono" onClick={() => { setInput(example); inputRef.current?.focus(); }}>{example}</button>
          ))}
        </div>
      </Card>
    </>
  );
}
