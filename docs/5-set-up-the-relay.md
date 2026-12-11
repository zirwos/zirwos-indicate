# Step 5: Set up your relay (the free cloud part)

[← Put it together](4-assemble.md) · Next: [Put the software on the board →](6-flash-the-firmware.md)

## What the relay is, and why you need one

Your work account can't talk to a light on your desk directly, and you don't want your desk light reaching into your company's systems. So there's a small go-between, the **relay**:

- Teams, Outlook, Slack and your scripts **send** your status to the relay.
- The Indicate **asks** the relay for your status every few seconds.

The relay is a [Cloudflare Worker](glossary.md#cloudflare-worker), a tiny program that runs on Cloudflare's servers. You run your own copy on your own free Cloudflare account, so your data stays yours. It also gives you two web pages: a **setup page** at `/` and a **settings app** at `/app`.

## What you need

- A home computer (Windows, macOS or Linux). Don't use your work computer.
- [Node.js](https://nodejs.org) version 20 or newer. Install the "LTS" version and accept the defaults.
- A free [Cloudflare account](https://dash.cloudflare.com/sign-up).
- This repository on your computer: on GitHub, click **Code > Download ZIP** and unzip it, or use `git clone`.

## 5.1 Deploy it

Open a terminal (on Windows: **PowerShell**; on macOS: **Terminal**) in the `relay` folder of this repository, then run these one at a time:

```sh
npm install            # downloads the tools the relay needs (a minute or two)
npx wrangler login     # opens your browser: sign in to Cloudflare and click Allow
npm run deploy         # puts the relay on Cloudflare
```

At the end, the last command prints your **relay address**, something like:

```
https://zirwos-indicate-relay.<your-name>.workers.dev
```

Copy it somewhere: you'll need it several times.

**Check it worked:** open `<your relay address>/health` in a browser. You should see `{"ok":true,...}`.

## 5.2 Set three passwords ("secrets")

The relay needs a few passwords. Cloudflare stores them safely; they never go in any file in this repository.

First, make two long random strings. Run this twice and copy each result:

```sh
node -e "console.log(require('crypto').randomBytes(24).toString('base64url'))"
```

Then run each command below. Each one asks you to paste a value:

```sh
npx wrangler secret put ADMIN_KEY            # paste the first random string
npx wrangler secret put APP_PASSWORD         # type a password you'll use to sign in to the settings app
npx wrangler secret put APP_SESSION_SECRET   # paste the second random string
```

| Secret | What it's for | Needed? |
|---|---|---|
| `ADMIN_KEY` | Lets you create keys for a new Indicate. Keep it private. | Yes |
| `APP_PASSWORD` | Your sign-in password for the settings app at `/app` | Yes |
| `APP_SESSION_SECRET` | Keeps you signed in to the settings app safely | Recommended |
| `APP_DEVICE` | Which device the settings app manages. Only set it if you don't use the ID `indicate-01`. | Usually no |
| `KNOCK_WEBHOOK`, `KNOCK_SLACK`, `KNOCK_NTFY` | Backup places to send knock alerts. It's easier to paste these in the settings app instead. | No |

Save `ADMIN_KEY` and `APP_PASSWORD` in your password manager.

## 5.3 Create keys for your Indicate

Each Indicate has a name, its **device ID** (for example `indicate-01`), and two keys:

| Key | Starts with | Who uses it |
|---|---|---|
| **Device key** | `zdv_` | Only the Indicate, to read your status |
| **Ingest key** | `zin_` | Your Teams/Outlook flows, Slack and scripts, to send your status in |

The easy way: open your relay address in **Chrome or Edge**, go to step 3 of the setup page, **Create keys for this device**, and paste your `ADMIN_KEY`.

Or from the terminal:

```sh
curl -X POST https://<your relay address>/v1/admin/devices/indicate-01 -H "x-zirwos-admin: <your ADMIN_KEY>"
```

**The keys are shown only once.** The relay keeps only a one-way hash of each, so it can check a key but can never show it again. Save both keys in your password manager.

## 5.4 (Optional) Save your settings in a local file

The firmware update tool and the Windows USB setup script read your relay details from a file:

1. In the `relay` folder, copy `SECRETS.example.json` to a new file named `SECRETS-do-not-share.json`.
2. Fill in your relay address, device ID and both keys.

Git is set up to ignore this file, so it can't be uploaded by accident. Don't email it or paste it anywhere.

## Check before moving on

- [ ] `<relay address>/health` shows `{"ok":true,...}`
- [ ] You saved your relay address, `ADMIN_KEY`, `APP_PASSWORD`, device ID, device key and ingest key
- [ ] You can sign in at `<relay address>/app` with your `APP_PASSWORD`

Next: [Put the software on the board →](6-flash-the-firmware.md)
