// Runs after electron-builder assembles the .app and before it signs it. Chromium's network process (the one that
// actually opens the socket to the controller) lives in a helper bundle with its own Info.plist, and macOS' "Local
// Network" permission needs the usage description on that bundle too - otherwise LAN connections are refused with no
// prompt at all. Patch every helper the same way the main bundle is patched via build.mac.extendInfo.
const { execFileSync } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');

exports.default = async function afterPack(context) {
  if (context.electronPlatformName !== 'darwin') return;
  const appPath = path.join(context.appOutDir, `${context.packager.appInfo.productFilename}.app`);
  const frameworks = path.join(appPath, 'Contents', 'Frameworks');
  for (const entry of fs.readdirSync(frameworks)) {
    if (!/Helper.*\.app$/.test(entry)) continue;
    const plist = path.join(frameworks, entry, 'Contents', 'Info.plist');
    const buddy = (cmd) => {
      try {
        execFileSync('/usr/libexec/PlistBuddy', ['-c', cmd, plist], { stdio: 'ignore' });
      } catch {
        // key already present - fine
      }
    };
    buddy('Add :NSLocalNetworkUsageDescription string TheMoonFarm connects to your grow-box controller on the local network.');
    buddy('Add :NSBonjourServices array');
    buddy('Add :NSBonjourServices:0 string _wss._tcp');
  }
};
