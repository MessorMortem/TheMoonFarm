const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('moonfarm', {
  isDesktop: true,
  platform: process.platform,
  // Pin (or, with an empty pem, unpin) the certificate accepted for a controller host.
  setPinnedCert: (host, pem) => ipcRenderer.invoke('moonfarm:set-pinned-cert', host, pem),
  // Direct mDNS lookup of a `.local` name (bypasses a stuck OS/Chromium resolver); resolves to an IPv4 or null.
  resolveHost: (host) => ipcRenderer.invoke('moonfarm:resolve-host', host),
  // Drop cached DNS results and pooled connections (call before retrying after a network change).
  resetNetwork: () => ipcRenderer.invoke('moonfarm:reset-network'),
  // Called when the controller's certificate was refused, with details for the UI to show.
  onCertRejected: (callback) => {
    const listener = (_event, info) => callback(info);
    ipcRenderer.on('moonfarm:cert-rejected', listener);
    return () => ipcRenderer.removeListener('moonfarm:cert-rejected', listener);
  },
});
