import { useCallback, useEffect, useRef, useState } from 'react';

// Poll `fetcher` every `intervalSeconds` while the tab is visible.
// - The latest fetcher is kept in a ref, so an inline function never restarts the timer.
// - Only one request is in flight at a time; a refresh requested meanwhile runs right after.
// - The last good data is kept when a poll fails, so pages can show "last known" values.
export default function usePolling(fetcher, intervalSeconds = 5) {
  const [data, setData] = useState(null);
  const [error, setError] = useState(null);
  const [loading, setLoading] = useState(true);
  const [lastUpdated, setLastUpdated] = useState(null);

  const fetcherRef = useRef(fetcher);
  fetcherRef.current = fetcher;
  const mounted = useRef(true);
  const inFlight = useRef(false);
  const queued = useRef(false);

  const refresh = useCallback(async () => {
    if (inFlight.current) {
      queued.current = true;
      return;
    }
    inFlight.current = true;
    try {
      const next = await fetcherRef.current();
      if (!mounted.current) return;
      setData(next);
      setError(null);
      setLastUpdated(new Date());
    } catch (nextError) {
      if (!mounted.current) return;
      setError(nextError instanceof Error ? nextError : new Error(String(nextError)));
    } finally {
      inFlight.current = false;
      if (mounted.current) setLoading(false);
      if (queued.current && mounted.current) {
        queued.current = false;
        refresh();
      }
    }
  }, []);

  useEffect(() => {
    mounted.current = true;
    const tick = () => { if (!document.hidden) refresh(); };
    const onVisibility = () => { if (!document.hidden) refresh(); };
    tick();
    const timer = window.setInterval(tick, intervalSeconds * 1000);
    document.addEventListener('visibilitychange', onVisibility);
    return () => {
      mounted.current = false;
      window.clearInterval(timer);
      document.removeEventListener('visibilitychange', onVisibility);
    };
  }, [refresh, intervalSeconds]);

  return { data, error, loading, lastUpdated, refresh };
}
