import { createTheme } from '@mui/material/styles';

// Custom palette instead of MUI's defaults - a plant-growth green as the primary accent (matches the
// device's own LEAF/WATERING icon set), a cool "moon" lavender as the secondary accent, and a near-black
// background with a faint green tint rather than MUI's default flat grey.
export const theme = createTheme({
  palette: {
    mode: 'dark',
    background: {
      default: '#0a0d0b',
      paper: '#121613',
    },
    primary: {
      main: '#5fd98a',
      contrastText: '#04140a',
    },
    secondary: {
      main: '#a5b4fc',
      contrastText: '#0b0d1f',
    },
    warning: {
      main: '#f0b429',
    },
    error: {
      main: '#f2685c',
    },
    info: {
      main: '#5bc8e8',
    },
    success: {
      main: '#5fd98a',
    },
    divider: 'rgba(255,255,255,0.08)',
    text: {
      primary: 'rgba(255,255,255,0.92)',
      secondary: 'rgba(255,255,255,0.58)',
    },
  },
  shape: {
    borderRadius: 14,
  },
  typography: {
    fontFamily: '"Inter", system-ui, sans-serif',
    h1: { fontWeight: 600, letterSpacing: -0.5 },
    h2: { fontWeight: 600, letterSpacing: -0.5 },
    h3: { fontWeight: 600, letterSpacing: -0.3 },
    h4: { fontWeight: 600, letterSpacing: -0.3 },
    h5: { fontWeight: 600 },
    h6: { fontWeight: 600 },
    button: { fontWeight: 600, textTransform: 'none' },
  },
  components: {
    MuiPaper: {
      styleOverrides: {
        root: {
          backgroundImage: 'none',
        },
      },
    },
    MuiCard: {
      styleOverrides: {
        root: {
          border: '1px solid rgba(255,255,255,0.08)',
          backgroundColor: '#121613',
        },
      },
    },
    MuiAppBar: {
      styleOverrides: {
        root: {
          backgroundImage: 'none',
          backgroundColor: 'rgba(10,13,11,0.85)',
          backdropFilter: 'blur(10px)',
        },
      },
    },
    MuiButton: {
      styleOverrides: {
        root: {
          borderRadius: 10,
        },
      },
    },
    MuiChip: {
      styleOverrides: {
        root: {
          fontWeight: 600,
        },
      },
    },
  },
});
