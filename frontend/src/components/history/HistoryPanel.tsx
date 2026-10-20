import { useMemo, useState } from 'react';
import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Chip from '@mui/material/Chip';
import Button from '@mui/material/Button';
import IconButton from '@mui/material/IconButton';
import Tooltip from '@mui/material/Tooltip';
import Divider from '@mui/material/Divider';
import CircularProgress from '@mui/material/CircularProgress';
import ToggleButton from '@mui/material/ToggleButton';
import ToggleButtonGroup from '@mui/material/ToggleButtonGroup';
import Switch from '@mui/material/Switch';
import FormControlLabel from '@mui/material/FormControlLabel';
import ZoomInIcon from '@mui/icons-material/ZoomIn';
import ZoomOutIcon from '@mui/icons-material/ZoomOut';
import ChevronLeftIcon from '@mui/icons-material/ChevronLeft';
import ChevronRightIcon from '@mui/icons-material/ChevronRight';
import RestartAltIcon from '@mui/icons-material/RestartAlt';
import type { GetHistoryRequest, HistoryReply, HistorySummary, Settings } from '../../api/types';
import { useHistory } from '../../hooks/useHistory';
import { buildConfigEpochs, buildOfflineGaps, buildRangeWindows, buildSamplePoints, smoothPoints } from '../../history/transform';
import { CATEGORY_META, buildEventItems, type EventCategory, type HistoryEventItem } from '../../history/events';
import { deviceSecondsToMs } from '../../utils/deviceTime';
import { fanTitle, isCirculationFan, layoutFromCode, type FanName } from '../../utils/fanRole';
import { SERIES, type SeriesDef } from './seriesConfig';
import { TimelineChart } from './TimelineChart';
import { EventList } from './EventList';

const HOUR = 3600_000;
const PRESETS = [
  { key: '1h', label: '1 h', ms: HOUR },
  { key: '6h', label: '6 h', ms: 6 * HOUR },
  { key: '24h', label: '24 h', ms: 24 * HOUR },
  { key: '3d', label: '3 d', ms: 72 * HOUR },
  { key: '7d', label: '7 d', ms: 168 * HOUR },
] as const;
type PresetKey = (typeof PRESETS)[number]['key'];

const MIN_SPAN_MS = 60_000;
const DEFAULT_VISIBLE = new Set(SERIES.filter((s) => s.defaultVisible).map((s) => s.key));
const DEFAULT_CATEGORIES = new Set(
  (Object.keys(CATEGORY_META) as EventCategory[]).filter((c) => CATEGORY_META[c].defaultOn),
);

export function HistoryPanel({
  sendGetHistory,
  historySummary,
  currentSettings,
}: {
  sendGetHistory: (request: GetHistoryRequest) => Promise<HistoryReply>;
  historySummary: HistorySummary | undefined;
  // Fallback for the target bands when the loaded window holds no `config` event (see buildConfigEpochs).
  currentSettings: Settings | undefined;
}) {
  const [rangeKey, setRangeKey] = useState<PresetKey>('24h');
  const [zoom, setZoom] = useState<[number, number] | null>(null);
  const [visibleSeries, setVisibleSeries] = useState<Set<string>>(DEFAULT_VISIBLE);
  const [categories, setCategories] = useState<Set<EventCategory>>(DEFAULT_CATEGORIES);
  const [selectedEventId, setSelectedEventId] = useState<number | null>(null);
  const [smooth, setSmooth] = useState(false);

  const rangeMs = PRESETS.find((p) => p.key === rangeKey)!.ms;
  const { records, loading, error, reload } = useHistory(sendGetHistory, historySummary, rangeMs / HOUR);

  const points = useMemo(() => buildSamplePoints(records), [records]);
  const allEvents = useMemo(() => buildEventItems(records), [records]);

  const earliestT = records.length > 0 ? deviceSecondsToMs(records[0].t) : 0;
  const latestT = records.length > 0 ? deviceSecondsToMs(records[records.length - 1].t) : 0;

  // The default view follows the newest data; a zoom pins an explicit window instead.
  const view: [number, number] = zoom ?? [latestT - rangeMs, latestT];
  const [v0, v1] = view;

  const configEpochs = useMemo(() => buildConfigEpochs(records, earliestT, latestT, currentSettings), [records, earliestT, latestT, currentSettings]);
  const tempRangeWindows = useMemo(() => buildRangeWindows(records, 'temp_range', earliestT, latestT), [records, earliestT, latestT]);
  const humidityRangeWindows = useMemo(
    () => buildRangeWindows(records, 'humidity_range', earliestT, latestT),
    [records, earliestT, latestT],
  );
  const offlineGaps = useMemo(() => buildOfflineGaps(records), [records]);

  // Averaging window follows the zoom: wide enough to calm the post-watering noise, never so wide it hides the shape.
  const smoothWindowMs = Math.min(30 * 60_000, Math.max(60_000, (v1 - v0) / 60));
  const displayPoints = useMemo(
    () => (smooth ? smoothPoints(points, smoothWindowMs, latestT) : points),
    [smooth, points, smoothWindowMs, latestT],
  );

  // A fan that temperature control doesn't drive is a circulation fan, not an intake/exhaust one (latest config wins).
  const series = useMemo<SeriesDef[]>(() => {
    const latest = configEpochs[configEpochs.length - 1];
    if (!latest) return SERIES;
    const rename = (fan: FanName, label: string) =>
      isCirculationFan(fan, layoutFromCode(latest.fanLayout)) ? label.replace(/^(Intake|Exhaust)/, fanTitle(fan, true).replace(' fan', '')) : label;
    return SERIES.map((s) =>
      s.key.startsWith('intake') && (s.key.endsWith('Duty') || s.key.endsWith('Rpm'))
        ? { ...s, label: rename('intake', s.label) }
        : s.key.startsWith('exhaust')
          ? { ...s, label: rename('exhaust', s.label) }
          : s,
    );
  }, [configEpochs]);

  const eventsInView = useMemo(() => allEvents.filter((e) => e.t >= v0 && e.t <= v1), [allEvents, v0, v1]);
  const counts = useMemo(() => {
    const result = Object.fromEntries((Object.keys(CATEGORY_META) as EventCategory[]).map((c) => [c, 0])) as Record<EventCategory, number>;
    for (const e of eventsInView) result[e.category]++;
    return result;
  }, [eventsInView]);
  const enabledEvents = useMemo(() => allEvents.filter((e) => categories.has(e.category)), [allEvents, categories]);
  const listedEvents = useMemo(() => enabledEvents.filter((e) => e.t >= v0 && e.t <= v1), [enabledEvents, v0, v1]);

  // --- view control ---------------------------------------------------------------------------------------------
  // Keeps a requested window inside the loaded data (with a little slack) and above a minimum width.
  const setView = (from: number, to: number) => {
    let span = Math.max(MIN_SPAN_MS, to - from);
    const coverage = Math.max(MIN_SPAN_MS, latestT - earliestT);
    if (span >= coverage * 1.1) {
      setZoom([earliestT, latestT]);
      return;
    }
    let a = from;
    const slack = span * 0.05;
    if (a < earliestT - slack) a = earliestT - slack;
    if (a + span > latestT + slack) a = latestT + slack - span;
    span = Math.max(MIN_SPAN_MS, span);
    setZoom([a, a + span]);
  };
  const zoomBy = (factor: number, anchor: number = (v0 + v1) / 2) => setView(anchor - (anchor - v0) * factor, anchor + (v1 - anchor) * factor);
  const pan = (deltaMs: number) => setView(v0 + deltaMs, v1 + deltaMs);
  const resetZoom = () => setZoom(null);

  const selectEvent = (event: HistoryEventItem) => {
    setSelectedEventId(event.id);
    const span = v1 - v0;
    // From a wide window jump in around the event; once already close, just keep the window and center it.
    if (span > 2 * HOUR) setView(event.t - 20 * 60_000, event.t + 20 * 60_000);
    else if (event.t < v0 || event.t > v1) setView(event.t - span / 2, event.t + span / 2);
  };

  const toggleSeries = (key: string) =>
    setVisibleSeries((current) => {
      const next = new Set(current);
      if (next.has(key)) next.delete(key);
      else next.add(key);
      return next;
    });
  const toggleCategory = (category: EventCategory) =>
    setCategories((current) => {
      const next = new Set(current);
      if (next.has(category)) next.delete(category);
      else next.add(category);
      return next;
    });

  if (historySummary !== undefined && !historySummary.ready) {
    return (
      <Card>
        <CardContent>
          <Typography color="text.secondary">
            This device has no history partition - the on-device log is disabled. Only live telemetry is available.
          </Typography>
        </CardContent>
      </Card>
    );
  }

  const spanLabel = (() => {
    const minutes = Math.round((v1 - v0) / 60_000);
    if (minutes < 90) return `${minutes} min`;
    if (minutes < 48 * 60) return `${(minutes / 60).toFixed(minutes % 60 === 0 ? 0 : 1)} h`;
    return `${(minutes / 1440).toFixed(1)} d`;
  })();

  return (
    <Card>
      <CardContent>
        <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between', flexWrap: 'wrap', gap: 1.5 }}>
          <Stack direction="row" spacing={1.5} sx={{ alignItems: 'center' }}>
            <Typography variant="overline" color="text.secondary">
              History
            </Typography>
            <Typography variant="caption" color="text.secondary">
              {latestT > 0 ? `${new Date(v0).toLocaleString([], { day: 'numeric', month: 'short', hour: '2-digit', minute: '2-digit' })} – ${new Date(v1).toLocaleString([], { day: 'numeric', month: 'short', hour: '2-digit', minute: '2-digit' })} · ${spanLabel}` : ''}
            </Typography>
            {loading && <CircularProgress size={16} />}
          </Stack>

          <Stack direction="row" spacing={1} sx={{ alignItems: 'center', flexWrap: 'wrap' }} useFlexGap>
            <ToggleButtonGroup
              size="small"
              exclusive
              value={zoom ? null : rangeKey}
              onChange={(_e, value: PresetKey | null) => {
                if (value) {
                  setRangeKey(value);
                  setZoom(null);
                  setSelectedEventId(null);
                }
              }}
            >
              {PRESETS.map((p) => (
                <ToggleButton key={p.key} value={p.key} sx={{ px: 1.5 }}>
                  {p.label}
                </ToggleButton>
              ))}
            </ToggleButtonGroup>
            <Stack direction="row">
              <Tooltip title="Earlier">
                <IconButton size="small" onClick={() => pan(-(v1 - v0) * 0.5)}>
                  <ChevronLeftIcon fontSize="small" />
                </IconButton>
              </Tooltip>
              <Tooltip title="Later">
                <IconButton size="small" onClick={() => pan((v1 - v0) * 0.5)}>
                  <ChevronRightIcon fontSize="small" />
                </IconButton>
              </Tooltip>
              <Tooltip title="Zoom in">
                <IconButton size="small" onClick={() => zoomBy(0.5)}>
                  <ZoomInIcon fontSize="small" />
                </IconButton>
              </Tooltip>
              <Tooltip title="Zoom out">
                <IconButton size="small" onClick={() => zoomBy(2)}>
                  <ZoomOutIcon fontSize="small" />
                </IconButton>
              </Tooltip>
              <Tooltip title="Back to the latest data">
                <span>
                  <IconButton size="small" disabled={!zoom} onClick={resetZoom}>
                    <RestartAltIcon fontSize="small" />
                  </IconButton>
                </span>
              </Tooltip>
            </Stack>
            <Tooltip title={`Averages readings over about ${Math.max(1, Math.round(smoothWindowMs / 60_000))} min to calm noisy curves, e.g. humidity after watering`}>
              <FormControlLabel
                sx={{ ml: 0.5, mr: 0 }}
                control={<Switch size="small" checked={smooth} onChange={(_e, checked) => setSmooth(checked)} />}
                label={<Typography variant="body2">Smooth</Typography>}
              />
            </Tooltip>
          </Stack>
        </Stack>

        {error && (
          <Stack direction="row" spacing={1.5} sx={{ alignItems: 'center', mt: 1 }}>
            <Typography variant="body2" color="error">
              {error === 'history_unavailable'
                ? "Couldn't load history - the connection wasn't ready. It usually recovers on its own; otherwise:"
                : error}
            </Typography>
            <Button size="small" onClick={() => void reload()} disabled={loading}>
              Retry
            </Button>
          </Stack>
        )}

        <Stack direction="row" spacing={1} useFlexGap sx={{ mt: 1.5, mb: 1, flexWrap: 'wrap' }}>
          {series.map((s) => (
            <Chip
              key={s.key}
              size="small"
              label={s.label}
              onClick={() => toggleSeries(s.key)}
              sx={{
                bgcolor: visibleSeries.has(s.key) ? s.color : 'transparent',
                color: visibleSeries.has(s.key) ? '#04140a' : 'text.secondary',
                border: `1px solid ${s.color}`,
                fontWeight: 600,
              }}
            />
          ))}
        </Stack>

        {points.length === 0 && !loading ? (
          <Typography variant="body2" color="text.secondary" sx={{ py: 4, textAlign: 'center' }}>
            No history recorded in this period yet.
          </Typography>
        ) : (
          <>
            <TimelineChart
              points={displayPoints}
              series={series}
              smooth={smooth}
              visibleSeries={visibleSeries}
              view={view}
              latestT={latestT}
              configEpochs={configEpochs}
              tempRangeWindows={tempRangeWindows}
              humidityRangeWindows={humidityRangeWindows}
              offlineGaps={offlineGaps}
              events={enabledEvents}
              selectedEventId={selectedEventId}
              onSelectEvent={setSelectedEventId}
              onZoomTo={setView}
              onPan={pan}
              onZoomBy={zoomBy}
              onResetZoom={resetZoom}
            />

            <Stack direction="row" spacing={2} useFlexGap sx={{ mt: 1.5, flexWrap: 'wrap', alignItems: 'center' }}>
              <LegendSwatch color="#5bc8e8" opacity={0.3} label="Below range" />
              <LegendSwatch color="#f2685c" opacity={0.3} label="Above range" />
              <LegendSwatch color="#8a8f98" opacity={0.35} label="Offline / no data" dashed />
              <Typography variant="caption" color="text.secondary" sx={{ ml: 'auto' }}>
                Drag to zoom · ⌘/Ctrl + scroll to zoom · scroll sideways to pan · double-click to reset
              </Typography>
            </Stack>

            <Divider sx={{ my: 2.5 }} />

            <EventList
              events={listedEvents}
              counts={counts}
              enabled={categories}
              onToggleCategory={toggleCategory}
              selectedId={selectedEventId}
              onSelect={selectEvent}
              multiDay={v1 - v0 > 20 * HOUR}
            />
          </>
        )}
      </CardContent>
    </Card>
  );
}

function LegendSwatch({ color, opacity, label, dashed }: { color: string; opacity: number; label: string; dashed?: boolean }) {
  return (
    <Stack direction="row" sx={{ alignItems: 'center', gap: 0.75 }}>
      <Stack
        sx={{
          width: 14,
          height: 14,
          borderRadius: 0.5,
          bgcolor: color,
          opacity,
          border: dashed ? `1px dashed ${color}` : 'none',
        }}
      />
      <Typography variant="caption" color="text.secondary">
        {label}
      </Typography>
    </Stack>
  );
}
