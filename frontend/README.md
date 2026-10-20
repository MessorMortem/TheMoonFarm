# React + TypeScript + Vite

This template provides a minimal setup to get React working in Vite with HMR and some Oxlint rules.

Currently, two official plugins are available:

- [@vitejs/plugin-react](https://github.com/vitejs/vite-plugin-react/blob/main/packages/plugin-react) uses [Oxc](https://oxc.rs)
- [@vitejs/plugin-react-swc](https://github.com/vitejs/vite-plugin-react/blob/main/packages/plugin-react-swc) uses [SWC](https://swc.rs/)

## React Compiler

The React Compiler is not enabled on this template because of its impact on dev & build performances. To add it, see [this documentation](https://react.dev/learn/react-compiler/installation).

## Expanding the Oxlint configuration

If you are developing a production application, we recommend enabling type-aware lint rules by installing `oxlint-tsgolint` and editing `.oxlintrc.json`:

```json
{
  "$schema": "./node_modules/oxlint/configuration_schema.json",
  "plugins": ["react", "typescript", "oxc"],
  "options": {
    "typeAware": true
  },
  "rules": {
    "react/rules-of-hooks": "error",
    "react/only-export-components": ["warn", { "allowConstantExport": true }]
  }
}
```

See the [Oxlint rules documentation](https://oxc.rs/docs/guide/usage/linter/rules) for the full list of rules and categories.

## Desktop app (Electron)

`electron/` wraps the built web app in a desktop window. Beyond hosting the page it does two things a browser can't:

- **Certificate pinning.** The controller serves `wss://` with a self-signed certificate. In a controller's settings
  load its `secrets_cert.pem`; the app then accepts exactly that certificate for that host (and reports a mismatch
  with both fingerprints if the device presents another one).
- **macOS Local Network permission.** macOS blocks LAN access for apps until the user allows it. The Info.plist
  entries (main and helper bundles, see `electron/afterPack.cjs`) and a small mDNS query at startup make the system
  ask on first launch. If connections fail with `ERR_ADDRESS_UNREACHABLE` and no prompt ever appeared, change the
  `appId` in `package.json` and run `tccutil reset All <old appId>`: macOS can remember a silent denial per bundle id.

Commands (run in `frontend/`):

| Command | What it does |
|---|---|
| `npm run desktop:dev` | Electron window against the running `npm run dev` server |
| `npm run desktop:run` | Build the web app and open it in Electron |
| `npm run desktop:pack` | Build installers for the current OS into `release/` |

macOS builds are made by hand on a Mac (`.dmg`, ad-hoc signed, no notarization). Windows (`.exe` installer + portable)
and Linux (`.AppImage`) are built by `.forgejo/workflows/desktop.yml` on the `linux-build` runner (two parallel jobs, one per OS) for every
`v*` tag or manual run; installers land in the workflow artifacts and, when a `RELEASE_TOKEN` secret exists, on the
Forgejo release, whose notes are the subjects of the commits touching `frontend/` since the previous tag - write
commit subjects as the changelog entries you want users to read.
