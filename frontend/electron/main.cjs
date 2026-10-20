// Desktop shell for the web frontend. Its main job beyond hosting the window: the controller serves wss:// with a
// self-signed certificate, which a browser can only reach after a manual exception. Here the user supplies the
// controller's certificate (secrets_cert.pem) and we accept exactly that certificate for that host - pinning,
// not "accept anything".
const { app, BrowserWindow, Menu, ipcMain, shell, session } = require('electron');
const path = require('node:path');
const crypto = require('node:crypto');
const dgram = require('node:dgram');
const { resolveMdns } = require('./mdns.cjs');

// Windows: no menu bar and no native title bar - the renderer draws a compact title bar of its own (title, drag area)
// and the system's minimize/maximize/close buttons are overlaid on its right edge (titleBarOverlay keeps snap layouts
// working). TITLE_BAR_HEIGHT must match the height of that bar (WindowTitleBar in ConnectionBar.tsx).
// Linux: no menu bar either; the app header doubles as the title bar with the same overlay buttons, so its height is
// the header's toolbar height. macOS keeps its native window, which already looks right.
const isMac = process.platform === 'darwin';
const isWindows = process.platform === 'win32';
const TITLE_BAR_HEIGHT = isWindows ? 32 : 56;

const pinnedCerts = new Map(); // lower-cased hostname -> normalized PEM body

const normalizePem = (pem) =>
  String(pem)
    .replace(/-----(BEGIN|END) CERTIFICATE-----/g, '')
    .replace(/\s+/g, '');

ipcMain.handle('moonfarm:set-pinned-cert', (_event, host, pem) => {
  if (typeof host !== 'string' || !host) return;
  if (typeof pem === 'string' && pem.trim()) pinnedCerts.set(host.toLowerCase(), normalizePem(pem));
  else pinnedCerts.delete(host.toLowerCase());
});

// Resolves a `.local` name by asking the network directly (see mdns.cjs) and, on success, pins the same certificate for
// the resulting IP so the renderer can connect to the address instead of the name. Returns null when nothing answers -
// the renderer then falls back to the name itself.
ipcMain.handle('moonfarm:resolve-host', async (_event, host) => {
  if (typeof host !== 'string' || !host.toLowerCase().endsWith('.local')) return null;
  const ip = await resolveMdns(host);
  const pinned = pinnedCerts.get(host.toLowerCase());
  if (ip && pinned !== undefined) pinnedCerts.set(ip, pinned);
  return ip;
});

// Chromium caches DNS results (including failures) and keeps pooled sockets bound to the network they were opened on.
// After the machine moves to another network (or the controller's address changed) a retry would otherwise keep
// hitting the stale entry - the renderer asks for a clean slate before it retries.
ipcMain.handle('moonfarm:reset-network', async () => {
  try {
    await session.defaultSession.clearHostResolverCache();
    await session.defaultSession.closeAllConnections();
  } catch {
    // best effort
  }
});

// Fires for every connection whose certificate fails normal validation (self-signed, wrong host name). Accept it only
// when it is byte-for-byte the certificate pinned for that host; anything else stays rejected. (Preferred over
// setCertificateVerifyProc, whose per-host result cache keeps a failed attempt failing after the pin is corrected.)
app.on('certificate-error', (event, _webContents, url, _error, certificate, callback) => {
  event.preventDefault();
  let host = '';
  try {
    host = new URL(url).hostname.replace(/^\[|\]$/g, '').toLowerCase();
  } catch {
    // unparseable URL -> no pin -> rejected below
  }
  const pinned = pinnedCerts.get(host);
  const ok = pinned !== undefined && normalizePem(certificate.data) === pinned;
  callback(ok);
  if (!ok) {
    // Surface *why* to the UI - a browser-style WebSocket error carries no detail, and "cert mismatch" vs "no cert
    // pasted" vs "wrong host" are otherwise indistinguishable to the user.
    const fingerprint = (b64) => 'sha256/' + crypto.createHash('sha256').update(Buffer.from(b64, 'base64')).digest('base64');
    let pinnedFp = null;
    try {
      if (pinned !== undefined) pinnedFp = fingerprint(pinned);
    } catch {
      pinnedFp = 'unreadable';
    }
    const info = { host, error: _error, presented: certificate.fingerprint, pinned: pinnedFp, pinnedFor: [...pinnedCerts.keys()] };
    console.log('certificate rejected', JSON.stringify(info));
    for (const w of BrowserWindow.getAllWindows()) w.webContents.send('moonfarm:cert-rejected', info);
  }
});

function createWindow() {
  const win = new BrowserWindow({
    width: 1280,
    height: 860,
    // Supported window range: 800x560 minimum, 1280x860 default; anything larger is just more room (the content is
    // capped at the `lg` container width and centred).
    minWidth: 800,
    minHeight: 560,
    backgroundColor: '#0b0f0d',
    title: 'TheMoonFarm',
    ...(isMac
      ? {}
      : {
          titleBarStyle: 'hidden',
          titleBarOverlay: { color: '#0a0d0b', symbolColor: '#e6efe9', height: TITLE_BAR_HEIGHT },
        }),
    webPreferences: {
      preload: path.join(__dirname, 'preload.cjs'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      // Alert sounds must play while the window is in the background and nobody has clicked in it recently.
      autoplayPolicy: 'no-user-gesture-required',
    },
  });

  // Never navigate the app window away, and open external links in the system browser.
  win.webContents.setWindowOpenHandler(({ url }) => {
    if (/^https?:/.test(url)) void shell.openExternal(url);
    return { action: 'deny' };
  });
  win.webContents.on('will-navigate', (event, url) => {
    if (!url.startsWith(win.webContents.getURL().split('#')[0].replace(/[^/]*$/, ''))) event.preventDefault();
  });

  const devUrl = process.env.ELECTRON_DEV_URL;
  if (devUrl) void win.loadURL(devUrl);
  else void win.loadFile(path.join(__dirname, '..', 'dist', 'index.html'));
}

// macOS gates LAN access behind a "Local Network" permission, and the Chromium network process of an Electron app
// never triggers that prompt itself - the app then fails silently (connection errors, no dialog, no entry in
// System Settings -> Privacy & Security -> Local Network). A multicast mDNS query from this process is a
// reliable trigger, so the prompt appears on first launch.
function requestLocalNetworkAccess() {
  if (process.platform !== 'darwin') return;
  const socket = dgram.createSocket('udp4');
  socket.on('error', () => socket.close());
  // Minimal mDNS query: PTR for _wss._tcp.local (the service the controller advertises).
  const labels = ['_wss', '_tcp', 'local'];
  const name = Buffer.concat([...labels.map((l) => Buffer.concat([Buffer.from([l.length]), Buffer.from(l)])), Buffer.from([0])]);
  const header = Buffer.from([0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0]);
  const question = Buffer.concat([header, name, Buffer.from([0, 12, 0, 1])]);
  socket.send(question, 5353, '224.0.0.251', () => socket.close());
}

// One window per user: a second launch just focuses the running instance instead of opening a duplicate that would
// compete for the controller's few TLS sessions.
if (!app.requestSingleInstanceLock()) {
  app.quit();
} else {
  app.on('second-instance', () => {
    const [win] = BrowserWindow.getAllWindows();
    if (win) {
      if (win.isMinimized()) win.restore();
      win.focus();
    }
  });
}

app.whenReady().then(() => {
  if (!isMac) Menu.setApplicationMenu(null);
  requestLocalNetworkAccess();
  createWindow();
});

// Quit on every platform (not the usual macOS "stay alive without windows"): this is a control panel, and a lingering
// background instance would keep its connection to the controller open for nothing.
app.on('window-all-closed', () => {
  app.quit();
});
