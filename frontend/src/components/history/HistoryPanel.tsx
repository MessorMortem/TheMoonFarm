import { useMemo, useState } from 'react';
import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Chip from '@mui/material/Chip';
import Button from '@mui/material/Button';
import CircularProgress from '@mui/material/CircularProgress';
import FormControlLabel from '@mui/material/FormControlLabel';
import Switch from '@mui/material/Switch';
import type { GetHistoryRequest, HistoryReply, HistorySummary } from '../../api/types';
import { useHistory } from '../../hooks/useHistory';
import {
  buildConfigEpochs,
  buildEventMarkers,
  buildOfflineGaps,
  buildRangeWindows,
  buildSamplePoints,
} from '../../history/transform';
import { BOOLEAN_TRACKS, SERIES } from './seriesConfig';
import { HistoryChart } from './HistoryChart';
import { BooleanTrackStrip } from './BooleanTrackStrip';

const DEFAULT_VISIBLE = new Set(SERIES.filter((s) => s.defaultVisible).map((s) => s.key));

export function HistoryPanel({
  sendGetHistory,
  historySummary,
}: {
  sendGetHistory: (request: GetHistoryRequest) => Promise<HistoryReply>;
  historySummary: HistorySummary | undefined;
}) {
  const { records, loading, error, reload } = useHistory(sendGetHistory, historySummary);
  const [visibleSeries, setVisibleSeries] = useState<Set<string>>(DEFAULT_VISIBLE);
  const [showMarkers, setShowMarkers] = useState(true);
  // Frozen once at mount - only used as a placeholder window end before any records have loaded.
  const [mountedAtMs] = useState(() => Date.now());

  const toggleSeries = (key: string) => {
    setVisibleSeries((current) => {
      const next = new Set(current);
      if (next.has(key)) next.delete(key);
      else next.add(key);
      return next;
    });
  };

  const points = useMemo(() => buildSamplePoints(records), [records]);
  const domain = useMemo((): [number, number] => {
    if (points.length === 0) {
      return [mountedAtMs - 24 * 3600 * 1000, mountedAtMs];
    }
    return [points[0].t, points[points.length - 1].t];
  }, [points, mountedAtMs]);

  const tempRangeWindows = useMemo(() => buildRangeWindows(records, 'temp_range', domain[0], domain[1]), [records, domain]);
  const humidityRangeWindows = useMemo(
    () => buildRangeWindows(records, 'humidity_range', domain[0], domain[1]),
    [records, domain],
  );
  const configEpochs = useMemo(() => buildConfigEpochs(records, domain[1]), [records, domain]);
  const offlineGaps = useMemo(() => buildOfflineGaps(records), [records]);
  const eventMarkers = useMemo(() => buildEventMarkers(records), [records]);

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

  return (
    <Card>
      <CardContent>
        <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between', flexWrap: 'wrap', gap: 1 }}>
          <Typography variant="overline" color="text.secondary">
            History (last 24h)
          </Typography>
          <Stack direction="row" sx={{ alignItems: 'center', gap: 1.5 }}>
            {loading && <CircularProgress size={16} />}
            <FormControlLabel
              control={<Switch size="small" checked={showMarkers} onChange={(e) => setShowMarkers(e.target.checked)} />}
              label={<Typography variant="caption">Event markers</Typography>}
            />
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
          {SERIES.map((s) => (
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
            No history recorded in the last 24 hours yet.
          </Typography>
        ) : (
          <>
            <HistoryChart
              points={points}
              visibleSeries={visibleSeries}
              series={SERIES}
              domain={domain}
              tempConfigEpochs={configEpochs}
              humidityConfigEpochs={configEpochs}
              tempRangeWindows={tempRangeWindows}
              humidityRangeWindows={humidityRangeWindows}
              offlineGaps={offlineGaps}
              eventMarkers={eventMarkers}
              showMarkers={showMarkers}
            />

            <Stack spacing={0.75} sx={{ mt: 2 }}>
              {BOOLEAN_TRACKS.map((track, index) => (
                <BooleanTrackStrip
                  key={track.key}
                  label={track.label}
                  color={track.color}
                  points={points}
                  pick={(p) => p[track.key]}
                  domain={domain}
                  showAxis={index === BOOLEAN_TRACKS.length - 1}
                />
              ))}
            </Stack>

            <Stack direction="row" spacing={2} sx={{ mt: 2, flexWrap: 'wrap' }}>
              <LegendSwatch color="#5bc8e8" opacity={0.3} label="Below range" />
              <LegendSwatch color="#f2685c" opacity={0.3} label="Above range" />
              <LegendSwatch color="#8a8f98" opacity={0.35} label="Offline / no data" dashed />
            </Stack>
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
