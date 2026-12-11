# Contributing

Thanks for helping. Issues and pull requests are welcome for the firmware, the relay, the enclosure and the guides.

- **Never commit secrets.** That means no `.pem` signing key, no `SECRETS-do-not-share.json`, no `.dev.vars`, and no relay keys (`zdv_`, `zin_`) or passwords. `.gitignore` covers the usual files; check `git status` before you commit anyway.
- **Firmware:** keep the board responsive. LVGL runs on the main loop, and the relay client must never block it for long. Bump `FW_VERSION` in `config.h`, and add new commands to `docs/reference-protocol.md`.
- **Relay:** edit `relay/webapp-src/`, then run `npm run build:app` so that `relay/app.js` matches. Check with `npx wrangler deploy --dry-run`.
- **Hardware:** include the STEP file along with any STL you change, and say what you printed it on.
- **Guides:** the numbered guides in `docs/` are written for beginners. Use short sentences, exact steps, and plain words (add new terms to `docs/glossary.md`). Start each guide with what you need and end it with a check. Test the steps on a fresh setup if you can.
- **Print files:** keep the `<code>-<part>-<MATERIAL>.stl` naming, and put mounts in their own folder under `hardware/print-files/2-mounts/`.

Ideas that would help:

- A firmware setting to turn the display and touch 180°, for the screen on the left (in progress)
- Google Calendar and Google Meet sources
- A 5 V barrel-jack variant of the enclosure