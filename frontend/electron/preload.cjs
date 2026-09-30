const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('moonfarm', {
  isDesktop: true,
  platform: process.platform,
  // Pin (or, with an empty pem, unpin) the certificate accepted for a controller host.
  setPinnedCert: (host, pem) => ipcRenderer.invoke('moonfarm:set-pinned-cert', host, pem),
  // Drop cached DNS results and pooled connections (call before retrying after a network change).
  resetNetwork: () => ipcRenderer.invoke('moonfarm:reset-network'),
  // Called when the controller's certificate was refused, with details for the UI to show.
  onCertRejected: (callback) => {
    const listener = (_event, info) => callback(info);
    ipcRenderer.on('moonfarm:cert-rejected', listener);
    return () => ipcRenderer.removeListener('moonfarm:cert-rejected', listener);
  },
});
