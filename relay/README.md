# Relay

Your own small cloud go-between: your sources send your status here, and the Indicate picks it up.

**Just want to set it up?** Follow [Step 5: Set up your relay](../docs/5-set-up-the-relay.md).

Technically, it's a Cloudflare Worker, with one Durable Object per Indicate. It receives status from your sources, merges it, and answers the Indicate's polls. It also serves:

- `/`: the setup page. It talks to the Indicate over Web Serial or Web Bluetooth.
- `/app`: the settings app, behind a sign-in with your `APP_PASSWORD`.
- `/health`: a liveness check.

```sh
npm install
npx wrangler login
npm run deploy
npx wrangler secret put ADMIN_KEY
npx wrangler secret put APP_PASSWORD
npx wrangler secret put APP_SESSION_SECRET
```

The full steps are in [step 5](../docs/5-set-up-the-relay.md), and the sources in [step 8](../docs/8-connect-status-sources.md).

| File | What it does |
|---|---|
| `worker.js` | API routes, the Device Durable Object, source merging, knock delivery, firmware hosting |
| `webapp-src/` | Source of the settings app. `npm run build:app` turns it into `app.js`. Edit here, not in `app.js`. |
| `app.js` | The built settings app (generated and committed, so `wrangler deploy` works without a build step) |
| `app.html` | The setup page |
| `publish-firmware.js` | `--init` creates your signing key. With no flag, it signs a built `.bin` and uploads it to your relay. |
| `SECRETS.example.json` | Copy to `SECRETS-do-not-share.json` (git-ignored) for `publish-firmware.js` and the USB setup script |
| `.dev.vars.example` | Copy to `.dev.vars` (git-ignored) for `wrangler dev` |

Keys are compared as SHA-256 hashes and never stored in plain text. The Cloudflare free plan is plenty for a handful of devices.