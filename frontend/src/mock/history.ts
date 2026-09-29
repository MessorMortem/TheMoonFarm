// Answers get_history (docs/network-api.md §5.4) against the bundled synthetic 24h sample
// (docs/mock-data/history-sample.json, see its README) instead of a real device - same from/since_unix/
// limit/more paging contract, so useHistory's loading loop doesn't need a mock-specific code path.
import type { GetHistoryRequest, HistoryReply, HistoryRecord } from '../api/types';
import { msToDeviceSeconds } from '../utils/deviceTime';
import historySampleRaw from '../../../docs/mock-data/history-sample.json?raw';

interface RawHistorySample {
  records: HistoryRecord[];
}

// The fixture stores true UTC; mock `state` messages carry no `clock` field, so they behave like the legacy firmware
// and this shifts the records the way that firmware did - keeps the client-side compat path exercised.
const ALL_RECORDS: HistoryRecord[] = (JSON.parse(historySampleRaw) as RawHistorySample).records
  .map((r) => ({ ...r, t: msToDeviceSeconds(r.t * 1000) }))
  .sort((a, b) => (a.t - b.t) || (a.c - b.c));

const DEFAULT_LIMIT = 40;
const MAX_LIMIT = 64;

export function queryMockHistory(request: GetHistoryRequest): HistoryReply {
  const limit = Math.min(request.limit ?? DEFAULT_LIMIT, MAX_LIMIT);

  // Deliberately ignores `since_unix` - the fixture is a fixed-date synthetic 24h window (see
  // docs/mock-data/README.md), not a rolling one, so filtering it against the real wall clock would
  // just filter the whole thing out. Only `from` (cursor-based paging) is honored.
  let candidates = ALL_RECORDS;
  if (request.from !== undefined && request.from > 0) {
    candidates = candidates.filter((r) => r.c >= request.from!);
  }

  const page = candidates.slice(0, limit);
  const lastCursor = ALL_RECORDS.at(-1)?.c ?? 0;
  const next = page.length > 0 ? page[page.length - 1].c + 1 : (request.from ?? lastCursor + 1);
  const more = candidates.length > page.length;

  return { type: 'history', ok: true, records: page, next, more };
}
