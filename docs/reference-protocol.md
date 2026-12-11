# Command reference

[← All guides](README.md)

This page is for scripts, tinkering and contributors. **You don't need it to build or use an Indicate.** It lists every JSON command the Indicate understands, as of firmware 2.2.0. The "Since" column shows the firmware version that added each one.

## How commands are sent

- **One JSON object per line.** Any keys can be combined in one object. Unknown keys are ignored.
- **Over USB:** serial at 115200 baud. Close the Arduino Serial Monitor first.
- **Over Bluetooth:** only while setup mode is open (hold the screen for 3 s). The first line must be `{"code":"123456"}`, the code shown on the screen.
- **Through the relay:** the relay sends the same keys in its answer to each poll, and `/push` accepts them from your scripts (see [step 8](8-connect-status-sources.md#webhooks-and-scripts)).

The setup page, the settings app, the USB setup script and your own scripts all use these same lines.

## Status

| Command | What it does | Since |
|---|---|---|
| `{"status":"busy","src":"Teams"}` | Sets the status: `busy`, `away`, `available` or `ooo`. `src` shows in the top chip and marks that source as alive. | 1.0 |
| `{"status":"away","by":"manual"}` | The same as choosing it on the screen: holds until the current meeting ends, else until the next one starts, else for 1 hour | 1.0 |
| `{"note":"Back Monday"}` | Text under Away or Out of office | 1.0 |
| `"act":"call"\|"meeting"\|"presenting"\|"focus"` | Sent with `status` (from Teams activity or a current calendar meeting). Absent means no activity. Ignored while a status set by touch is holding. | 1.3 |
| `"act_since":<epoch>` | When the activity started. Shown as "since 10:05" for a call with nothing on the calendar. | 1.3 |
| `"back":"YYYY-MM-DD"` or `"back_at":<epoch>` | While out of office: when you're back. Shown as Back at 3:00 PM / Back tomorrow / Back Monday..., moved to the next office-hours day. | 1.8 |
| `{"ooo_msg":{"label":"Auto-reply is on","text":"Urgent? Use Slack"}}` | The two lines under Out of office. An empty string hides a line. `{"ooo_msg":"reset"}` restores the defaults. | 2.1.3 |

Out of office comes from a source or the status picker; it isn't in the tap cycle.

**On the Busy screen** the colour block reads "<owner> is in a call / in a meeting / presenting / focusing", plus "with <name>" when known. The card shows the title and "for the next N min", then "wrapping up, N s left" in the last minute. Online meetings (Teams, Zoom, Meet, Webex) read as "in a call", others as "in a meeting".

## Meetings and agenda

| Command | What it does | Since |
|---|---|---|
| `{"meeting":{"title":"Design review","via":"Teams","start":1764712800,"end":1764714600,"with":"Priya"}}` | The meeting happening now (epoch seconds). `with` (optional) is the other person's first name. `null` clears it. | 1.0 (`with` 1.3) |
| `{"next":{"title":"Standup","via":"Teams","start":...,"end":...}}` | The next meeting. The countdown screen shows from 5 min out, and the red lamp pulses for the last 2 min. | 1.0 |
| `"agenda":[{"title":"Standup","via":"Teams","start":...,"end":...}, ...]` | From the relay: up to 30 events from 14 h ago to 76 h ahead, no all-day events. Shown as Today, Tomorrow and the day after. | 1.5 (3 days in 1.6) |
| `{"titles":true\|false}` | Show meeting titles and who it's with (default on). Off: "Alex is in a call" and "Teams until 11:30" only. | 1.3 |

## Focus, notifications and the idle clock

| Command | What it does | Since |
|---|---|---|
| `{"focus":{"minutes":25,"session":2,"of":4}}` | Starts a focus timer. `{"focus":null}` ends it. | 1.0 |
| `{"notify":{"src":"Slack","from":"#hardware","text":"Are the prints done?"}}` | Adds a notification card (newest first, 3 kept). The lamp flashes once. | 1.0 |
| `{"weather":{"t":41,"d":"Cloudy","hi":46,"lo":33}}` | Weather for the idle clock and screensaver | 1.0 |

## Device settings

All of these are saved on the Indicate.

| Command | What it does | Since |
|---|---|---|
| `{"owner":"Alex"}` | Your first name, for the Knock screen and the Busy line | 1.0 |
| `{"tz":"PST8PDT,M3.2.0,M11.1.0"}` | Time zone, in POSIX format (default Pacific) | 1.0 |
| `{"time":1764712800}` | Sets the clock (epoch seconds) when there's no Wi-Fi. With Wi-Fi, the clock syncs from `pool.ntp.org`. | 1.0 |
| `{"demo":false}` | Demo data is on until a real source sends a status or meeting | 1.0 |
| `{"lock":true\|false}` | Visitor lock (default on). On: a tap shows "Hold to change status", and holding 1.2 s opens the picker. Off: a tap steps through Available, Busy, Away. | 1.2 |
| `{"brightness":60}` | Lamp brightness, 5 to 100 (% of the 40% USB power cap) | 1.4 |
| `{"colors":{"red":"#ff2010","amber":"#ffa000","green":"#00ff40"}}` | Lamp colours (`busy`, `away`, `available` also work as names). `{"colors":"reset"}` restores #FF0000, #FFA000, #00FF00. | 1.4 |
| `{"hours":{"on":true,"days":[1,2,3,4,5],"start":"09:00","end":"17:00"}}` | Office hours. Day 0 is Sunday. Overnight ranges work. Default: on, Mon to Fri, 9:00 to 17:00. | 1.4 |
| `{"saver":{"rotate":true\|false}}` | When on (default), the screensaver cycles logo, clock and weather (9 s each) while offline or after hours | 1.6 |
| `{"fx":"all"}` or a name | Plays a light show: `christmas`, `halloween`, `july4`, `newyear`, `valentine`, `stpatrick`, `easter`, `thanksgiving`, `rainbow`, or `off` | 2.1 |
| `{"holidays":false}` | Turns the automatic holiday light shows off | 2.1 |
| `{"flip":true\|false}` | Turns the picture and touch 180°, for the screen on the left (off by default, saved). Shown as `flip` in `{"get":"settings"}`. Not yet tested on a built Indicate. | 2.2 |

**Office hours** need a real clock. Inside office hours the status screen stays on (no screensaver, idle clock or dimming). After hours the lamps are off and the screensaver runs 1 min after the last touch, even while Busy; a tap wakes the screen. With office hours off, or no clock yet, the backlight dims after 10 min without a touch and the screensaver comes after 15 min (not while Busy).

**Settings from the settings app** (1.7): the relay's answer can carry `{"settings":{"v":<version>,"brightness":..,"colors":{..},"hours":{..},"saver":{..},"lock":..,"titles":..}}` with only the fields set in the app. The Indicate applies each version once. A later change on the Indicate sticks until the app saves a new version. Since 2.0 the Indicate posts `{applied, settings}` to `POST /v1/d/:id/state` at boot and on every change, so the app shows the real values.

## Wi-Fi

| Command | What it does | Since |
|---|---|---|
| `{"wifi":{"ssid":"Home","pass":"..."}}` | Adds a network to the saved list (up to 5, newest first) and joins it | 1.0 (list in 1.4) |
| `{"wifi_forget":"Home"}` | Removes a saved network | 1.4 |
| `{"get":"wifi_list"}` | Saved network names, the one connected, signal strength, clock sync state. Never passwords. | 1.4 |
| `{"get":"wifi_ui"}`, `{"wifi_ui":"scan"\|"other"\|"back"}` | Drives the on-screen Wi-Fi setup for bench tests. Never takes or reports a password. | 1.2 |

The Indicate joins the strongest saved network in range, tries the next one if that fails, and looks again every 30 s while offline. A hidden network is tried directly.

## Relay connection and secrets

| Command | What it does | Since |
|---|---|---|
| `{"relay":{"url":"https://...","id":"indicate-01","key":"zdv_...","ingest":"zin_..."}}` | Sets the relay address, device ID and device key. `ingest` (optional) is stored only for the PIN-protected Secrets screen and is never sent back. | 1.1 (`ingest` 1.2) |
| `{"get":"relay"}` | Connection state: Wi-Fi, address, last HTTP code, seconds since the last good answer, `fails`, `dropped`, `full_s_ago`, `uptime_s`, `heap_int_min`, `reset`, `safe`, `update`. Shows `"ingest":"set"` rather than the key. | 1.1 |
| `{"get":"secrets"}` | Which Secrets page is open, whether a PIN is set, failed tries, lockout seconds. Never returns a value. There is no command to read or reset the PIN. | 1.2 |

**Keeping the connection healthy** (1.4 onwards): the Indicate asks for its full state every 5 min even when nothing changed, rejoins Wi-Fi after 5 min without a good answer, and restarts itself (when nobody is touching it) after 15 min, or if a request hangs for 90 s.

## Screens and bench testing

| Command | What it does | Since |
|---|---|---|
| `{"show":"focus"}` | Opens a screen for 60 s: `boot`, `status`, `countdown`, `focus`, `idle`, `notify`, `knock`, `setup`, `screensaver`, `sources`, `menu`, `wifi`, `secrets`, `settings`, `agenda` | 1.0 |
| `{"setup":"close"}` | Closes Bluetooth setup | |
| `{"sim":"tap"\|"hold"\|"pick_busy"\|"pick_away"\|"pick_available"\|"pick_ooo"\|"cancel"\|"undo"\|"knock"}` | Runs the same code a touch would | 1.2 (`pick_ooo` 1.6.1) |
| `{"get":"state"}` | The current state, including `lock`, `titles`, `bright`, `office` (1 inside office hours, 0 after, -1 not in use) and `clock` | 1.0 |
| `{"get":"settings"}` | Brightness, colours, hours (with `now`), clock source (`ntp`, `set` or `unset`), time zone, local time, `saver_rotate`, `ooo_msg` | 1.4 |
| `{"get":"card"}` | The words on the Busy or Away screen right now | 1.3 |
| `{"get":"agenda"}` | `{"agenda":{"relay":true,"received":N,"today":M}}` (M counts the 3 days) | 1.6 |
| `{"get":"ui"}`, `{"get":"perf"}` | Layout and performance details, for development | |

In demo mode, tapping the top strip of any screen steps through all the screens.

## Events from the Indicate

The Indicate prints these over USB and Bluetooth, and sends the important ones to the relay.

| Event | When |
|---|---|
| `{"event":"boot",...}` | It started |
| `{"event":"status","status":"away","by":"tap","until":...}`, `{"event":"undo"}` | Status changed on the screen, or was undone |
| `{"event":"knock","at":...,"nid":"..."}` | Someone pressed Knock (see below) |
| `{"event":"focus","state":"paused\|running\|ended\|done"}` | Focus timer changes |
| `{"event":"setup","state":"open\|closed"}`, `{"event":"paired"}` | Bluetooth setup |
| `{"event":"wifi","state":"connecting\|connected\|lost"}`, `{"event":"wifi_forget"}` | Wi-Fi changes |
| `{"event":"relay","state":"rejoin_wifi\|restart"}` | The relay watchdog acted |
| `{"event":"brightness"}`, `{"event":"color"}`, `{"event":"settings","from":"relay"}` | Settings changed |

## Relay side (firmware 2.0 onwards)

**Knocks.** The Indicate posts `{"event":"knock","at":..,"nid":".."}` to `POST /v1/d/:id/event` (device key) and retries for 15 min; `nid` stops duplicates. The answer's `fwd` is `sent`, `pending` (the relay retries after 30 s, 2, 5 and 15 min) or `none`. Destinations (Teams, Slack incoming webhook, ntfy) are pasted into the settings app's Knock page and stored in the relay, never sent back to the browser. The Worker secrets `KNOCK_WEBHOOK`, `KNOCK_SLACK` and `KNOCK_NTFY` are a fallback. At most one knock per minute is forwarded; Teams gets an Adaptive Card.

**Updates over Wi-Fi.** `node publish-firmware.js` signs the built file with your `.pem` key and uploads it. Poll answers then carry `fw {v,size,sha,sig,go}`, and the Indicate downloads `GET /v1/d/:id/fw?v=` after you press Install update. A new version has 10 minutes to reach the relay; otherwise, or if it crashes first, the Indicate goes back to the previous one.

**Health.** Each poll reports `up`, `heap` (lowest free internal memory, KB), `rr` (why it last restarted), `safe` and `crash` (a summary of the stored crash report). Three crashes soon after boot start **safe mode**: dim lamps and screen, lower Wi-Fi power, and the relay delayed by 30 s. A frozen screen restarts after 30 s. The settings app's Restart button sends `reboot` in the poll answer.

**Red lamp.** In a meeting or call (from the calendar or Teams) it takes a slow breath every 5 s. Any other Busy is solid.
