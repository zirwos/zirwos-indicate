# Step 8: Connect Teams, Outlook, Slack and more

[← Connect the Indicate](7-connect-the-indicate.md) · Next: [Everyday use →](9-everyday-use.md)

Your **sources** are the things that know your status: your calendar, Teams, Slack, a script. Each one **sends** your status to your relay, and the Indicate picks it up from there. Nothing plugs into your work computer, and nothing reaches into your company's systems from outside.

## Which ones do I need?

You only need **one**. Pick what fits your workplace:

| You use | Set up | What you get |
|---|---|---|
| Outlook calendar | [Flow A](#flow-a-calendar-every-5-minutes) | Busy in meetings, Out of office on OOF days, the meeting card, countdown and agenda. **Start here.** |
| Microsoft Teams | [Flow B](#flow-b-live-teams-presence-every-minute-optional) (with Flow A) | Your live Teams status, including calls, Do not disturb and Be right back |
| Teams for knock alerts | [Flow C](#flow-c-knock-alerts-in-teams-every-minute-optional), or paste a webhook in the settings app | A Teams message when someone taps Knock |
| Slack | [Slack](#slack) | Slack presence and status emoji |
| Home Assistant, Stream Deck, CI, scripts | [Webhooks](#webhooks-and-scripts) | Set the light from anything that can send a web request |

The **settings app** (`<relay address>/app`, **Sources** page) shows each source's address and a ready-to-copy example, and whether it's heard from each one recently.

## The two things every source needs

In the steps below:

- `<relay>` means your relay address, for example `https://zirwos-indicate-relay.<your-name>.workers.dev`
- `<id>` means your device ID, for example `indicate-01`

Every request carries your **ingest key** (the one starting `zin_`) in a header named `x-zirwos-key`.

| Address | Method | What it takes |
|---|---|---|
| `<relay>/v1/d/<id>/calendar` | POST | Outlook events for the next day or more: `{"events":[...]}` |
| `<relay>/v1/d/<id>/teams` | POST | Live Teams presence: `{"availability":"Busy","activity":"InAMeeting"}` |
| `<relay>/v1/d/<id>/slack` | POST | Slack style: `{"presence":"active","status_text":"In a meeting","status_emoji":":spiral_calendar_pad:"}` |
| `<relay>/v1/d/<id>/push` | POST | Anything else: `{"status":"away","note":"Lunch"}`, `{"notify":{"src":"CI","text":"Build passed"}}`, weather |
| `<relay>/v1/d/<id>/knocks` | GET | Knocks since the last check, each delivered once, plus a ready-made `message` |
| `<relay>/v1/d/<id>/debug` | GET | Everything the relay holds and what it would show now |

## When sources disagree

The first one on this list wins:

1. A status you set in the settings app or with `/push`, while it holds.
2. Out of office, from any source.
3. Teams presence, if it's less than 5 minutes old.
4. Slack.
5. Your calendar.

A status you set by touching the Indicate beats all of these until your current meeting ends. You can change this order in the settings app, on the **Rules** page.

## Microsoft Teams and Outlook (Power Automate)

You build these flows in your own work account at [make.powerautomate.com](https://make.powerautomate.com). Flows A and C use the **HTTP** action, which needs a Power Automate premium licence. If your company blocks HTTP calls to outside hosts, see [If something is blocked](#if-something-is-blocked).

### Flow A: calendar (every 5 minutes)

This flow shows Busy during meetings, Out of office on all-day Out-of-office events, and Available otherwise. It also feeds the meeting card, the countdown and the agenda.

1. **Create** > **Scheduled cloud flow**. Name it *Indicate calendar* and set it to repeat every **5 minutes**.
2. Add **Office 365 Outlook** > **Get calendar view of events (V3)**. Calendar id: *Calendar*. Start time: `utcNow()`. End time: `addHours(utcNow(),76)`. These are expressions: click **fx** to enter them.
3. Add **Data Operation** > **Select**. From: the *value* output of the step above. In Map, add one row per key, with each value as an expression:

   | Key | Value expression |
   |---|---|
   | subject | `item()?['subject']` |
   | start | `item()?['start']` |
   | end | `item()?['end']` |
   | startWithTimeZone | `item()?['startWithTimeZone']` |
   | endWithTimeZone | `item()?['endWithTimeZone']` |
   | showAs | `item()?['showAs']` |
   | isAllDay | `item()?['isAllDay']` |
   | location | `item()?['location']` |

   This step trims each event, so meeting bodies and attendee lists never leave your tenant.
4. Add **HTTP**:
   - Method: **POST**.
   - URI: `<relay>/v1/d/<id>/calendar`.
   - Headers: `x-zirwos-key` = your ingest key, and `Content-Type` = `application/json`.
   - Body: `{ "events": @{body('Select')} }`.
5. In the HTTP action's **Settings**, turn on **Secure inputs**, so the key doesn't show in the run history.
6. **Save**, then **Test**. The HTTP step should return `{"ok":true,"events":N,...}`.

### Flow B: live Teams presence (every minute, optional)

This flow reads your real Teams status, including Be right back and Do not disturb. It uses a Microsoft Graph call, which some companies block. If yours does, Flow A alone still runs the light.

1. **Create** > **Scheduled cloud flow**. Name it *Indicate presence* and set it to run every **1 minute**.
2. Add **HTTP with Microsoft Entra ID (preauthorized)** > **Invoke an HTTP request**. For the connection, set both *Base Resource URL* and *Microsoft Entra ID Resource URI* to `https://graph.microsoft.com`.
3. Method **GET**, URL `https://graph.microsoft.com/v1.0/me/presence`.
4. Add **HTTP**. POST to `<relay>/v1/d/<id>/teams`, with the same two headers as Flow A. Body:

   ```json
   {
     "availability": "@{body('Invoke_an_HTTP_request')?['availability']}",
     "activity": "@{body('Invoke_an_HTTP_request')?['activity']}"
   }
   ```
5. Turn on **Secure inputs** and **Save**. Change your Teams status: the light should follow within about a minute.

### Flow C: knock alerts in Teams (every minute, optional)

1. **Create** > **Scheduled cloud flow**. Name it *Indicate knock* and set it to run every **1 minute**.
2. Add **HTTP**: **GET** `<relay>/v1/d/<id>/knocks` with the `x-zirwos-key` header. Turn on Secure inputs.
3. Add **Condition**: `body('HTTP')?['count']` *is greater than* `0`.
4. Under **If yes**, add **Microsoft Teams** > **Post message in a chat or channel**:
   - Post as: Flow bot.
   - Post in: Chat with Flow bot.
   - Recipient: you.
   - Message: `body('HTTP')?['message']`.

You can also send knocks to a Teams Workflows webhook, a Slack incoming webhook or your phone (through [ntfy](https://ntfy.sh)) without a flow. Paste the address in the settings app, under Device > Where a knock goes.

## Slack

Any Slack workflow, bot or script can POST your presence and status to `<relay>/v1/d/<id>/slack`.

- `presence` can be `active` or `away`.
- Status emoji map to statuses:
  - 🌴 means Out of office.
  - 📅 and 🎧 mean Busy.
- `status_text` shows under the status.

## Webhooks and scripts

Anything that can send an HTTP POST can set the light, such as Home Assistant, a Stream Deck, CI or a shell script:

```sh
curl -X POST <relay>/v1/d/<id>/push \
  -H "x-zirwos-key: <ingest key>" -H "content-type: application/json" \
  -d '{"status":"busy","note":"Recording","until":1767225600}'
```

`/push` accepts `status`, `note`, `until` (epoch seconds), `notify` and `weather`. The JSON keys are the same as in the [command reference](reference-protocol.md). The settings app's Sources tab shows a ready-to-copy curl command for each source.

## If something is blocked

| Symptom | Likely cause | What to do |
|---|---|---|
| The HTTP action is missing or marked premium | No premium licence on the flow | Use a licence that includes premium connectors, or send status from a script or Slack instead. |
| Save fails with "data loss prevention policy" | Company DLP blocks HTTP calls to outside hosts | Ask your IT team, or use Slack or webhooks only. |
| The HTTP step returns 401 | Wrong or missing `x-zirwos-key` | Copy the ingest key again, with no spaces. |
| A flow runs green but the light doesn't change | The board is offline, or a tapped status is holding | Check **Menu > Sources** on the Indicate, or `<relay>/v1/d/<id>/debug`. |
| Times are off by hours | The board's time zone | Set your time zone on the setup page. |

If a key ever leaks, create new keys with **Replace keys** on the setup page (or **Setup & keys** in the settings app). The old keys stop working at once. Then update your flows and the board.

Next: [Everyday use →](9-everyday-use.md)
