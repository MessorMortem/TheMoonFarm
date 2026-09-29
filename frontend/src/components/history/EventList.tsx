import { useEffect, useRef } from 'react';
import Box from '@mui/material/Box';
import Chip from '@mui/material/Chip';
import Stack from '@mui/material/Stack';
import Typography from '@mui/material/Typography';
import { CATEGORY_META, TONE_COLOR, type EventCategory, type HistoryEventItem } from '../../history/events';

const MAX_ROWS = 120;

export function EventList({
  events,
  counts,
  enabled,
  onToggleCategory,
  selectedId,
  onSelect,
  multiDay,
}: {
  events: HistoryEventItem[]; // already limited to the visible time window and enabled categories, oldest first
  counts: Record<EventCategory, number>;
  enabled: Set<EventCategory>;
  onToggleCategory: (category: EventCategory) => void;
  selectedId: number | null;
  onSelect: (event: HistoryEventItem) => void;
  multiDay: boolean;
}) {
  const rows = events.slice().reverse().slice(0, MAX_ROWS);
  const selectedRef = useRef<HTMLDivElement | null>(null);

  useEffect(() => {
    selectedRef.current?.scrollIntoView({ block: 'nearest' });
  }, [selectedId]);

  return (
    <Box>
      <Stack direction="row" spacing={1} useFlexGap sx={{ alignItems: 'center', flexWrap: 'wrap', mb: 1.5 }}>
        <Typography variant="overline" color="text.secondary" sx={{ mr: 1 }}>
          Events in view
        </Typography>
        {(Object.keys(CATEGORY_META) as EventCategory[]).map((category) => (
          <Chip
            key={category}
            size="small"
            variant={enabled.has(category) ? 'filled' : 'outlined'}
            color={enabled.has(category) ? 'primary' : 'default'}
            label={`${CATEGORY_META[category].label} · ${counts[category]}`}
            onClick={() => onToggleCategory(category)}
          />
        ))}
      </Stack>

      {rows.length === 0 ? (
        <Typography variant="body2" color="text.secondary" sx={{ py: 2 }}>
          Nothing in this time window for the selected categories.
        </Typography>
      ) : (
        <Box sx={{ maxHeight: 320, overflowY: 'auto', pr: 0.5 }}>
          {rows.map((event) => {
            const selected = event.id === selectedId;
            const when = new Date(event.t);
            return (
              <Box
                key={event.id}
                ref={selected ? selectedRef : undefined}
                onClick={() => onSelect(event)}
                sx={{
                  display: 'flex',
                  gap: 1.5,
                  alignItems: 'baseline',
                  py: 0.75,
                  px: 1,
                  borderRadius: 1,
                  cursor: 'pointer',
                  bgcolor: selected ? 'action.selected' : 'transparent',
                  '&:hover': { bgcolor: 'action.hover' },
                }}
              >
                <Box sx={{ width: 9, height: 9, borderRadius: '50%', bgcolor: TONE_COLOR[event.tone], flexShrink: 0, alignSelf: 'center' }} />
                <Typography variant="caption" color="text.secondary" sx={{ width: multiDay ? 108 : 64, flexShrink: 0, fontVariantNumeric: 'tabular-nums' }}>
                  {multiDay
                    ? when.toLocaleString([], { day: 'numeric', month: 'short', hour: '2-digit', minute: '2-digit' })
                    : when.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' })}
                </Typography>
                <Typography variant="body2" sx={{ fontWeight: 600 }}>
                  {event.title}
                </Typography>
                {event.detail && (
                  <Typography variant="caption" color="text.secondary" sx={{ minWidth: 0 }}>
                    {event.detail}
                  </Typography>
                )}
              </Box>
            );
          })}
          {events.length > MAX_ROWS && (
            <Typography variant="caption" color="text.secondary" sx={{ display: 'block', py: 1, px: 1 }}>
              Showing the latest {MAX_ROWS} of {events.length} - zoom in to see the rest.
            </Typography>
          )}
        </Box>
      )}
    </Box>
  );
}
