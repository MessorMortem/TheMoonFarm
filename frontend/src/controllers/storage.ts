export interface ControllerProfile {
  id: string;
  label: string;
  host: string;
  port: number;
  token: string;
  // PEM of the controller's self-signed certificate (secrets_cert.pem). Only used by the desktop app, which pins
  // it; a browser can't take a per-host certificate and ignores it.
  certPem?: string;
}

const CONTROLLERS_KEY = 'moonfarm.controllers';
const ACTIVE_ID_KEY = 'moonfarm.activeControllerId';

// Superseded by CONTROLLERS_KEY (a single-device credential slot from before multi-controller
// support) - read once for migration, never written again.
const LEGACY_CREDENTIALS_KEY = 'moonfarm.credentials';

function safeParse<T>(raw: string | null): T | null {
  if (!raw) return null;
  try {
    return JSON.parse(raw) as T;
  } catch {
    return null;
  }
}

function migrateLegacyCredentials_(): ControllerProfile[] | null {
  const legacy = safeParse<{ host: string; port: number; token: string }>(
    localStorage.getItem(LEGACY_CREDENTIALS_KEY),
  );
  if (!legacy) return null;

  const migrated: ControllerProfile[] = [
    { id: crypto.randomUUID(), label: legacy.host, host: legacy.host, port: legacy.port, token: legacy.token },
  ];
  localStorage.removeItem(LEGACY_CREDENTIALS_KEY);
  saveControllers(migrated);
  return migrated;
}

export function loadControllers(): ControllerProfile[] {
  const stored = safeParse<ControllerProfile[]>(localStorage.getItem(CONTROLLERS_KEY));
  if (stored) return stored;
  return migrateLegacyCredentials_() ?? [];
}

export function saveControllers(controllers: ControllerProfile[]) {
  try {
    localStorage.setItem(CONTROLLERS_KEY, JSON.stringify(controllers));
  } catch {
    // Best-effort only, same rationale as the rest of this app's localStorage use - a private/locked-down
    // tab can throw here, and losing the saved-controller convenience isn't worth surfacing an error for.
  }
}

export function loadActiveControllerId(): string | null {
  return localStorage.getItem(ACTIVE_ID_KEY);
}

export function saveActiveControllerId(id: string | null) {
  try {
    if (id) {
      localStorage.setItem(ACTIVE_ID_KEY, id);
    } else {
      localStorage.removeItem(ACTIVE_ID_KEY);
    }
  } catch {
    // Same rationale as saveControllers above.
  }
}
