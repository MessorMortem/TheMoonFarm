// Bridge exposed by electron/preload.cjs - absent when running in a plain browser.
interface Window {
  moonfarm?: {
    isDesktop: true;
    platform: string;
    setPinnedCert: (host: string, pem: string) => Promise<void>;
    resolveHost: (host: string) => Promise<string | null>;
    resetNetwork: () => Promise<void>;
    onCertRejected: (callback: (info: CertRejection) => void) => () => void;
  };
}

interface CertRejection {
  host: string;
  error: string;
  presented: string;
  pinned: string | null;
  pinnedFor: string[];
}
