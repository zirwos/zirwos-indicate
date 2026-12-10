# Zirwos Indicate control protocol (firmware 1.0.0)

One JSON object per line, over USB serial (115200 baud) or Bluetooth (setup mode only).
The relay, the web app, the desktop helper and any script all use the same lines.
Any key can be combined with others in one object. Unknown keys are ignored.

## Into the device

| Key | Example | What it does |
|---|---|---|
| status | `{"status":"busy","src":"Teams"}` | Sets the calendar/presence status: busy, away, available, ooo. `src` shows in the top chip and marks that source as alive. |
| status + by | `{"status":"away","by":"manual"}` | Same as a tap: holds until the current meeting ends, else until the next starts, else 1 hour. |
| note | `{"status":"ooo","note":"Back Monday, Dec 8"}` | Text under Away or Out of office. |
| meeting | `{"meeting":{"title":"Design review","via":"Teams","start":1764712800,"end":1764714600}}` | The meeting happening now (epoch seconds). `null` clears it. |
| next | `{"next":{"title":"Standup","via":"Teams","start":1764716400,"end":1764717300}}` | The next meeting. The countdown screen shows from 5 min out; the red lamp breathes for the last 2 min. |
| focus | `{"focus":{"minutes":25,"session":2,"of":4}}` | Starts a focus timer. `{"focus":null}` ends it. |
| notify | `{"notify":{"src":"Slack","from":"#hardware","text":"Are the prints done?"}}` | Adds a notification card (newest first, 3 kept). Lamp flashes once. |
| weather | `{"weather":{"t":41,"d":"Cloudy","hi":46,"lo":33}}` | For the idle clock. |
| time | `{"time":1764712800}` | Sets the clock (epoch seconds) when there is no Wi-Fi. |
| tz | `{"tz":"PST8PDT,M3.2.0,M11.1.0"}` | POSIX time zone, saved. |
| owner | `{"owner":"Alex"}` | Name on the Knock screen, saved. |
| wifi | `{"wifi":{"ssid":"Home","pass":"..."}}` | Saves Wi-Fi and connects. Clock then syncs over NTP. |
| demo | `{"demo":false}` | Demo data is on until a real source sends a status or meeting. |
| show | `{"show":"focus"}` | Jumps to a screen for 60 s: boot, status, countdown, focus, idle, notify, knock, setup, screensaver, sources. |
| get | `{"get":"state"}` | Replies with the current state. |

Over Bluetooth the first line must be `{"code":"123456"}`, the code shown on the setup screen.

## Out of the device

`{"event":"boot",...}`, `{"event":"status","status":"away","by":"tap","until":...}`, `{"event":"undo"}`,
`{"event":"knock","at":...}` (relay turns this into a Slack DM or phone ping), `{"event":"focus","state":"paused|running|ended|done"}`,
`{"event":"setup","state":"open|closed"}`, `{"event":"paired"}`, `{"event":"wifi","state":"connecting"}`.

## Touch

- Tap the colour block: next status, with a 4 s Undo bar.
- Hold anywhere 3 s: Bluetooth setup.
- Knock button (Busy or Away): visitor ping.
- First tap on the idle clock or screensaver only wakes the screen.
- Demo mode: tap the top strip of any screen to step through all screens.

## Added in 1.2.0

| Command | What it does |
|---|---|
| `{"show":"wifi"}` | Opens the on-screen Wi-Fi setup (scan, pick, type password). Credentials are saved only after the connection works. |
| `{"show":"secrets"}` | Opens the PIN pad for the Secrets screen. There is no command to read or reset the PIN. |
| `{"lock":true\|false}` | Visitor lock (default on). On: a tap on the colour only shows "Hold to change status"; hold 1.2 s opens the picker. Off: tap cycles Available, Busy, Away. |
| `{"relay":{...,"ingest":"zin_..."}}` | Stores the ingest key for the Secrets screen. Never echoed; `{"get":"relay"}` shows `"ingest":"set"`. |
| `{"get":"secrets"}` | Page, whether a PIN is set, failed tries, lockout seconds. Never returns a value. |
| `{"get":"wifi_ui"}`, `{"wifi_ui":"scan"\|"other"\|"back"}` | Bench/remote support for the Wi-Fi screen. Never takes or reports a password. |
| `{"sim":"tap"\|"hold"\|"pick_busy"\|"pick_away"\|"pick_available"\|"cancel"\|"undo"\|"knock"}` | Bench test: runs the same handlers a touch would. |
| `{"get":"ui"}` | Logo pill text geometry. |

Out of office is no longer in the tap cycle: it comes from a source (`{"status":"ooo"}`, the relay, Teams/Outlook). `{"get":"state"}` now includes `"lock"`.

## Added in 1.3.0: "Alex is in a call with Priya for the next 25 min"

| Key / command | What it does |
|---|---|
| `"act":"call"\|"meeting"\|"presenting"\|"focus"` | Sent with `status` by the relay (from Teams activity or a current calendar meeting). Absent means no activity. Ignored while a status you set by touch is holding. |
| `"act_since":<unix>` | When the activity started. Shown as "since 10:05" for a call with nothing on the calendar. |
| `"meeting":{...,"with":"Priya"}` | Optional first name of the other person. Shown as "<owner> is in a call with Priya". |
| `{"titles":true\|false}` | Show meeting title and who it's with (default on). Off: "Alex is in a call" and "Teams until 11:30" only. Also a Menu tile. In `{"get":"state"}`. |
| `{"get":"card"}` | Bench test: the words on the Busy/Away screen right now. |

Busy screen: line in the colour block is "<owner> is in a call / in a meeting / presenting / focusing" (+ "with <name>");
the card shows the title and "for the next N min", switching to "wrapping up, N s left" in the last minute.
Online meetings (via Teams, Zoom, Meet, Webex) read as "in a call", others as "in a meeting".

## Added in 1.4.0: Settings, office hours, several Wi-Fi networks

Menu has a new full-width **Settings** tile (Brightness, hours, colours). Everything below is saved on the Indicate.

| Key / command | What it does |
|---|---|
| `{"brightness":60}` | Lamp brightness, 5 to 100 (% of the 40% USB power cap). Menu: Settings, slider; all three lamps light while you drag. |
| `{"colors":{"red":"#ff2010","amber":"#ffa000","green":"#00ff40"}}` | Per-lamp colour (`busy`/`away`/`available` also accepted as names). Menu: Settings > Lamp colours, R/G/B sliders with live preview on the lamp. |
| `{"colors":"reset"}` | All three back to the defaults (#FF0000, #FFA000, #00FF00). The screen also has "Reset this light". |
| `{"hours":{"on":true,"days":[1,2,3,4,5],"start":"09:00","end":"17:00"}}` | Office hours. Days 0 = Sunday. Default on, Mon to Fri, 9:00 to 17:00. Overnight ranges work. |
| `{"get":"settings"}` | Brightness, colours, hours (with `"now"`), clock source (`ntp`/`set`/`unset`), time zone, local time. |
| `{"wifi":{"ssid":"Home","pass":"..."}}` | Now adds to the saved list (up to 5, newest first, oldest dropped) and joins it. |
| `{"wifi_forget":"Home"}` | Removes a saved network. |
| `{"get":"wifi_list"}` | Saved network names, the one connected, RSSI, NTP state. Never passwords. |
| `{"show":"settings"}` | Opens the Settings screen. |

Office hours need a real clock: NTP (pool.ntp.org) starts whenever Wi-Fi gets an address, in the saved time zone (default Pacific, `PST8PDT,M3.2.0,M11.1.0`).
- **Inside office hours:** the status screen stays on. No screensaver, no idle clock, no backlight dim.
- **After hours:** the lamps are off and the screensaver runs 1 min after the last touch (also while Busy). A tap wakes the screen.
- Office hours off, or no clock yet: same behaviour as 1.3.0.

Wi-Fi: the Indicate scans and joins the strongest saved network in range, tries the next one if that fails, and looks again every 30 s while offline (a hidden network is tried directly). Wi-Fi screen: saved networks are listed on its first page; tap one to "Connect now" or "Forget this network". "Add a network" scans; saved networks in the scan join without asking for the password again. The 1.3.0 network is moved into the list on first boot.

`{"get":"state"}` adds `"bright"`, `"office"` (1 inside, 0 after hours, -1 not in use) and `"clock"`.

Relay (calendar not refreshing until a reboot): the device now asks for the full state every 5 min even when nothing changed, only stores the relay's ETag once the update really reached the screen, rejoins Wi-Fi after 5 min without a good answer, and restarts itself (when nobody is touching it) after 15 min, or if a request hangs for 90 s. `{"get":"relay"}` adds `fails`, `dropped`, `full_s_ago`, `uptime_s`. Events: `{"event":"relay","state":"rejoin_wifi"|"restart"}`, `{"event":"wifi","state":"connected"|"lost"}`, `{"event":"brightness"}`, `{"event":"color"}`, `{"event":"wifi_forget"}`.

## Added in 1.5.0 (1.4.1: out-of-office lamps)

- **Out of office lamps:** a purple-pink glow sweeps down the three lamps and back up (4 s round trip), each lamp fading in and out.
- **Agenda screen:** tap the card under the status colour ("Next on calendar", the current meeting, etc.) to see today's events: time range, title, source, the running event highlighted, past events dimmed. Scroll with a drag. `{"show":"agenda"}` opens it.
- Relay key `"agenda":[{"title":"Standup","via":"Teams","start":..,"end":..}, ...]` (up to 12 events from 14 h ago to 30 h ahead, no all-day events). The device keeps the ones that fall on today in its own time zone. Needs the updated relay (agendaOut in indicate-relay/app.js); with the old relay the screen shows only the current and next meeting.

## Added in 1.6.0

- **Agenda is three days:** Today, Tomorrow and the day after, each with a heading and event count, scrolling with a drag. Relay `"agenda"` now covers 14 h back to 76 h ahead, up to 30 events. The rows live only while the screen is open (they used ~20 KB of internal RAM, which the relay's TLS connection needs).
- **Rotate screensaver:** when on (default), the screensaver cycles logo, clock, weather (9 s each; weather skipped if the relay hasn't sent any) but only when the Indicate is offline or after office hours. Otherwise it stays the classic logo. Offline also lets the screensaver run during office hours. Menu: Settings > Rotate screensaver. `{"saver":{"rotate":true|false}}`; `{"get":"settings"}` shows `saver_rotate`.
- `{"get":"agenda"}`: bench test, `{"agenda":{"relay":true,"received":N,"today":M}}` (M is the count over the 3 days).
- Fixes: a reboot (stack overflow) on the Agenda screen; relay watchdog now compares times signed and reports `age_ms`/`bad_ms` in its restart event.

## Added in 1.6.1

- Status picker (hold the colour block) now has Out of office as a fourth choice (purple-pink lamps with the fading sweep). Bench: {"sim":"pick_ooo"}.


## Added in 1.7.0

- **Device settings from the relay web app** (Device page > Lamps and Behaviour). The relay answer carries {"settings":{"v":<version>,"brightness":..,"colors":{..},"hours":{..},"saver":{"rotate":..},"lock":..,"titles":..}} (sparse: only fields set in the web app, same names as the USB commands). The device applies it once per  (stored as pref rs_v) and emits {"event":"settings","from":"relay"}. A later change on the device sticks until the web app saves a new version.


## Relay: knock to Teams

- A device `knock` event is forwarded to a Teams Power Automate webhook flow if the Worker secret `KNOCK_WEBHOOK` is set (`wrangler secret put KNOCK_WEBHOOK`), as an Adaptive Card; at most one per minute. The result shows next to the event under Device > From the device. Web app > Status > Try it has a test button.


- Knock destinations are chosen in the web app (Knock page): Teams (secret KNOCK_WEBHOOK), Slack incoming webhook (KNOCK_SLACK), phone push via ntfy (KNOCK_NTFY). Any combination; each needs its Worker secret.


- Knock addresses are pasted into the web app (Knock page) and stored in the Device object (app_knock_urls, never returned to the browser). The Worker secrets KNOCK_WEBHOOK / KNOCK_SLACK / KNOCK_NTFY remain as a fallback.


## Added in 1.8.0

- **Out of office shows when it ends.** Relay status answers carry `back` (a date, `YYYY-MM-DD`) or `back_at` (epoch) while the status is ooo: from consecutive all-day Outlook Out-of-office blocks, a timed OOF event, or a web-app hold. The screen says Back at 3:00 PM / Back today / Back tomorrow / Back Monday / Back Mon, Dec 21; dates move to the next office-hours day (Mon-Fri by default). Web-app holds can now be up to 2 weeks.


## 2.0.0: updates over Wi-Fi, knock delivery, 24/7 operation

**Knock.** The board posts `{"event":"knock","at":..,"nid":".."}` to `POST /v1/d/:id/event` (device key) and retries for 15 min.
`nid` stops duplicates. The answer's `fwd` is `sent`, `pending` (the relay retries after 30 s, 2, 5 and 15 min) or `none`.

**Updates.** Build, then `node publish-firmware.js` in `indicate-relay`, then press Install update (web app, Software page, or board Settings > Software).
The file is signed with `OTA-SIGNING-KEY-do-not-share.pem` (back it up; never share it). A new version has 10 minutes to reach the relay,
otherwise (or if it crashes first) the board returns to the previous one. Poll answers carry `fw {v,size,sha,sig,go}`; the file is `GET /v1/d/:id/fw?v=`.

**Health.** Each poll reports `up`, `heap` (lowest free internal KB), `rr` (why it last restarted), `safe` and `crash` (summary of the stored crash report).
Three crashes shortly after boot start safe mode: dim lamps and screen, lower Wi-Fi power, relay delayed 30 s. A frozen screen restarts after 30 s.
`{"get":"relay"}` also shows `heap_int_min`, `reset`, `safe`, `update`. Web app Restart sends `reboot` in the poll answer.
**Red lamp.** In a meeting or call (calendar or Teams) it takes a slow breath every 5 s; any other Busy is solid.

**Settings sync.** The board posts `{applied, settings}` to `POST /v1/d/:id/state` (device key) at boot and on every change. The web app shows those values; a web change is sent until the board reports it applied.

**Light shows (2.1.0).** `{"fx":"all"}` or a name (christmas, halloween, july4, newyear, valentine, stpatrick, easter, thanksgiving, rainbow) or `off`. `{"holidays":false}` turns the automatic holiday shows off. On the board: Menu > Light shows.


## 2.1.3: Out of office message

`{"ooo_msg":{"label":"Auto-reply is on","text":"Urgent? Use Slack"}}` sets the two lines under Out of office (an empty string hides a line). `{"ooo_msg":"reset"}` restores the defaults. They are saved on the board, shown in `{"get":"settings"}`, and can be set from the relay web app (Device > Out of office message).
