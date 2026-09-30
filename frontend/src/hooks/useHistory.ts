import { useCallback, useEffect, useRef, useState } from 'react';
import { msToDeviceSeconds } from '../utils/deviceTime';
import type { GetHistoryRequest, HistoryReply, HistoryRecord, HistorySummary } from '../api/types';

const PAGE_LIMIT = 64;
const PAGE_GUARD = 200; // hard stop against a misbehaving `more`/`next` pair looping forever

function dedupSort(records: HistoryRecord[]): HistoryRecord[] {
  const byCursor = new Map<number, HistoryRecord>();
  for (const record of records) byCursor.set(record.c, record);
  return Array.from(byCursor.values()).sort((a, b) => a.t - b.t || a.c - b.c);
}

// `hours` is how far back to load; raising it later reloads with the wider window (lowering it keeps what is loaded).
export function useHistory(
  sendGetHistory: (request: GetHistoryRequest) => Promise<HistoryReply>,
  historySummary: HistorySummary | undefined,
  hours: number,
) {
  const [records, setRecords] = useState<HistoryRecord[]>([]);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const lastLoadedNextRef = useRef<number | null>(null);
  const loadingRef = useRef(false);

  const loadedHoursRef = useRef(0);
  const recordsRef = useRef<HistoryRecord[]>([]);
  const lastAttemptAtRef = useRef(0);
  useEffect(() => {
    recordsRef.current = records;
  }, [records]);

  const loadAll = useCallback(async (windowHours: number) => {
    if (loadingRef.current) return;
    loadedHoursRef.current = windowHours;
    loadingRef.current = true;
    lastAttemptAtRef.current = Date.now();
    setLoading(true);
    setError(null);

    // Widening the window only needs what is older than what we already hold: stop paging as soon as we reach it.
    const knownMin = recordsRef.current.length > 0 ? recordsRef.current[0].c : null;

    const sinceUnix = msToDeviceSeconds(Date.now()) - windowHours * 3600;
    let all: HistoryRecord[] = [];
    let request: GetHistoryRequest = { since_unix: sinceUnix, limit: PAGE_LIMIT };
    let more = true;
    let guard = 0;

    while (more && guard < PAGE_GUARD) {
      guard++;
      const reply = await sendGetHistory(request);
      if (!reply.ok) {
        setError(reply.error ?? 'history_unavailable');
        more = false;
        break;
      }
      all = all.concat(reply.records);
      if (knownMin !== null && reply.records.some((r) => r.c >= knownMin)) {
        // Caught up with what we hold; the live tail below owns everything newer.
        break;
      }
      if (knownMin === null) lastLoadedNextRef.current = reply.next;
      more = reply.more;
      request = { from: reply.next, limit: PAGE_LIMIT };
    }

    setRecords((prev) => dedupSort(prev.concat(all)));
    setLoading(false);
    loadingRef.current = false;
  }, [sendGetHistory]);

  useEffect(() => {
    if (hours > loadedHoursRef.current) void loadAll(hours);
    // Deliberately keyed on `hours` only - reload() is exposed for an explicit refresh instead, so switching mock
    // scenarios etc. doesn't spam refetches.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [hours]);

  // Live tail: once the initial load has finished, watch the summary's cursor from the periodic `state`
  // broadcast and pull in only what's new instead of re-downloading everything (docs/network-api.md §5.4).
  const summaryReady = historySummary?.ready ?? false;
  const summaryNext = historySummary?.ready ? historySummary.next : undefined;

  useEffect(() => {
    if (!summaryReady || summaryNext === undefined) return;
    if (lastLoadedNextRef.current === null) return;
    if (summaryNext === lastLoadedNextRef.current) return;
    if (loadingRef.current) return;

    let cancelled = false;

    (async () => {
      loadingRef.current = true;
      let from = lastLoadedNextRef.current!;
      let appended: HistoryRecord[] = [];
      let more = true;
      let guard = 0;

      while (more && guard < PAGE_GUARD) {
        guard++;
        const reply = await sendGetHistory({ from, limit: PAGE_LIMIT });
        if (!reply.ok || cancelled) break;
        appended = appended.concat(reply.records);
        from = reply.next;
        lastLoadedNextRef.current = reply.next;
        more = reply.more;
      }

      if (!cancelled && appended.length > 0) {
        setRecords((prev) => dedupSort(prev.concat(appended)));
      }
      loadingRef.current = false;
    })();

    return () => {
      cancelled = true;
    };
  }, [summaryReady, summaryNext, sendGetHistory]);

  // A failed load (connection dropped mid-way, controller busy) heals itself: the next `state` broadcast means the
  // link is back, so retry - at most every 10 s.
  const failed = error !== null;
  useEffect(() => {
    if (!failed || !summaryReady || loadingRef.current) return;
    if (Date.now() - lastAttemptAtRef.current < 10_000) return;
    void loadAll(Math.max(hours, loadedHoursRef.current));
  }, [failed, summaryReady, summaryNext, hours, loadAll]);

  const reload = useCallback(() => loadAll(Math.max(hours, loadedHoursRef.current)), [loadAll, hours]);

  return { records, loading, error, reload };
}
