import { useCallback, useEffect, useState } from 'react';

// Poll while the document is visible, and keep the last good result during errors.
export default function usePolling(fetcher, intervalSeconds = 5) {
  const [data, setData] = useState(null);
  const [error, setError] = useState(null);
  const [loading, setLoading] = useState(true);
  const [lastUpdated, setLastUpdated] = useState(null);

  const refresh = useCallback(async () => {
    if (document.hidden) return;
    setLoading((current) => current && data === null);
    try {
      const next = await fetcher();
      setData(next);
      setError(null);
      setLastUpdated(new Date());
    } catch (nextError) {
      setError(nextError instanceof Error ? nextError : new Error(String(nextError)));
    } finally {
      setLoading(false);
    }
  }, [fetcher, data]);

  useEffect(() => {
    let active = true;
    const poll = async () => {
      if (active) await refresh();
    };
    const timer = window.setInterval(poll, intervalSeconds * 1000);
    const onVisibility = () => { if (!document.hidden) poll(); };
    document.addEventListener('visibilitychange', onVisibility);
    poll();
    return () => {
      active = false;
      window.clearInterval(timer);
      document.removeEventListener('visibilitychange', onVisibility);
    };
  }, [refresh, intervalSeconds]);

  return { data, error, loading, lastUpdated, refresh };
}
