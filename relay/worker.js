import { sanitizeDev, handleApp, appOp, computeWithConfig, COMPUTE_KEYS, meetingOut, addAct, agendaOut, forwardKnock, oooBackOut } from "./app.js";   // configuration web app (/app)
// Zirwos Indicate relay (Cloudflare Worker + one Durable Object per device)
//
// Sources push in, the device polls out. Nothing here ever reaches into anyone's tenant:
// Power Automate (or Slack, or a script) POSTs to the relay; the Indicate GETs its state.
//
//   POST /v1/d/:id/calendar  Outlook calendar view from Power Automate  (ingest key)
//   POST /v1/d/:id/teams     Teams presence {availability, activity}    (ingest key)
//   POST /v1/d/:id/push      Any protocol keys: status, note, notify... (ingest key)
//   POST /v1/d/:id/slack     Slack-style {presence, status_text, status_emoji} (ingest key)
//   GET  /v1/d/:id/poll      What the Indicate should show right now     (device key)
//   POST /v1/d/:id/event     Device events (knock, tap)                   (device key)
//   GET  /v1/d/:id/knocks    New knocks for a Power Automate poll        (ingest key)
//                            each knock once (server-side ack), or ?after=N for id > N; last hour only
//   GET  /v1/d/:id/debug     Everything the relay holds for this device  (ingest key)
//   POST /v1/admin/devices/:id   Create a device, returns fresh keys once (ADMIN_KEY secret)
//   GET  /  or  /setup       The setup web app (app.html)
//   GET  /health             Liveness JSON
//
// Keys go in the header  x-zirwos-key: <key>  (or ?key=<key> where a tool can't set headers).
// Keys are stored only as SHA-256 hashes.

import APP_HTML from "./app.html";

const PRESENCE_FRESH_S = 5 * 60;     // Teams presence older than this is ignored
const CALENDAR_FRESH_S = 26 * 3600;   // a calendar push covers the next day
const MANUAL_HOLD_S = 60 * 60;        // /push status without "until" holds for an hour
const NOTE_KEEP = 10;
const KNOCK_KEEP = 50;                // newest knocks kept for GET /knocks
const KNOCK_FRESH_S = 60 * 60;        // knocks older than this are never delivered

const TEAMS_MAP = {
  available: "available", availableidle: "available",
  busy: "busy", busyidle: "busy", donotdisturb: "busy", inacall: "busy", inaconferencecall: "busy",
  inameeting: "busy", presenting: "busy", urgentinterruptionsonly: "busy", focusing: "busy",
  away: "away", berightback: "away", offline: "away", offwork: "away",
  outofoffice: "ooo",
};

const enc = new TextEncoder();
async function sha256(s) {
  const d = await crypto.subtle.digest("SHA-256", enc.encode(s));
  return [...new Uint8Array(d)].map(b => b.toString(16).padStart(2, "0")).join("");
}
// Unambiguous lowercase alphabet (no i, l, o, 0, 1) so keys survive retyping from the screen.
const KEY_ALPHABET = "abcdefghjkmnpqrstuvwxyz23456789";
function randKey(prefix) {
  const b = crypto.getRandomValues(new Uint8Array(28));
  let s = "";
  for (const x of b) s += KEY_ALPHABET[x % KEY_ALPHABET.length];
  return prefix + s;
}
function safeEq(a, b) {
  if (a.length !== b.length) return false;
  let r = 0;
  for (let i = 0; i < a.length; i++) r |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return r === 0;
}
const json = (o, status = 200, extra = {}) =>
  new Response(JSON.stringify(o), { status, headers: { "content-type": "application/json", "cache-control": "no-store", ...extra } });

function parseTime(v) {
  if (v == null || v === "") return 0;
  if (typeof v === "number") return v > 1e12 ? Math.floor(v / 1000) : v;
  if (typeof v === "object") v = v.dateTime || v.date || "";   // Graph style {dateTime, timeZone}
  let s = String(v).trim();
  // Outlook V3 gives "2026-12-03T17:00:00.0000000" in UTC with no zone; trim to ms and assume UTC.
  s = s.replace(/(\.\d{3})\d+/, "$1");
  if (!/[zZ]|[+-]\d\d:?\d\d$/.test(s) && /T\d/.test(s)) s += "Z";
  const t = Date.parse(s);
  return isNaN(t) ? 0 : Math.floor(t / 1000);
}
function trimTitle(s) { return String(s || "Meeting").replace(/\s+/g, " ").trim().slice(0, 40); }
function viaOf(e) {
  const blob = `${e.location || ""} ${e.onlineMeetingProvider || ""} ${e.via || ""}`.toLowerCase();
  if (e.isOnlineMeeting || /teams/.test(blob)) return "Teams";
  if (/zoom/.test(blob)) return "Zoom";
  if (/meet\.google|google meet/.test(blob)) return "Meet";
  return e.via || "Outlook";
}
// "Who the meeting is with": the first name of the organizer, or of the first required attendee when the
// owner organised it. Only that first name is kept; email addresses and attendee lists are never stored.
function firstNameOf(c) {
  let s = "";
  if (c && typeof c === "object") {
    const ea = c.emailAddress || c;
    if (ea.name && !/@/.test(ea.name)) s = String(ea.name);
    else return localName(ea.address || "");
  } else s = String(c || "");
  s = s.trim();
  const m = s.match(/^"?([^"<]*?)"?\s*<[^>]+>$/);          // Priya Sharma <priya@x.com>
  if (m && m[1]) s = m[1];
  else if (/@/.test(s)) return localName(s);
  if (s.includes(",")) s = s.split(",")[1] || s;            // Sharma, Priya
  return s.trim().split(/\s+/)[0] || "";
}
function localName(addr) { return String(addr).split("@")[0].split(/[._\-+]/).filter(Boolean)[0] || ""; }
function capName(t) {
  t = String(t).replace(/[^\p{L}\p{N}'-]/gu, "");
  return t ? (t[0].toUpperCase() + t.slice(1).toLowerCase()).slice(0, 20) : "";
}
function withOf(e, owner) {
  if (typeof e.with === "string" && e.with.trim()) return capName(firstNameOf(e.with));
  const me = String(owner || "me").trim().split(/\s+/)[0].toLowerCase();
  let req = e.requiredAttendees ?? e.RequiredAttendees ?? e.attendees ?? [];
  if (typeof req === "string") req = req.split(";");
  const list = [e.organizer ?? e.Organizer, ...(Array.isArray(req) ? req : [])].filter(Boolean);
  for (const c of list) {
    const blob = (typeof c === "object" ? JSON.stringify(c) : String(c)).toLowerCase();
    if (me && blob.includes(me)) continue;                   // skip the owner
    const n = capName(firstNameOf(c));
    if (n) return n;
  }
  return "";
}
function normEvent(e, owner) {
  const start = parseTime(e.startWithTimeZone ?? e.start ?? e.Start);
  const end = parseTime(e.endWithTimeZone ?? e.end ?? e.End);
  const showAs = String(e.showAs ?? e.ShowAs ?? "busy").toLowerCase();
  const allDay = !!(e.isAllDay ?? e.IsAllDay ?? e.allDay);
  const cancelled = !!(e.isCancelled ?? e.IsCancelled);
  const ev = { title: trimTitle(e.subject ?? e.Subject ?? e.title), via: viaOf(e), start, end, showAs, allDay, cancelled };
  const w = withOf(e, owner);
  if (w) ev.with = w;
  return ev;
}

const KNOCK_RETRY_S = [30, 120, 300, 900];
async function noteForward(st, at, r, again) {   // delivery result next to the knock in "From the device"
  const cur = (await st.get("events")) || [];
  const e = cur.find(x => x.at === at && String(x.event).toLowerCase() === "knock");
  if (!e) return;
  e.fwd = r.sent.length ? "sent to " + r.sent.join(", ") + (r.failed.length ? "; failed " + r.failed.join(", ") : "") : "not sent: " + (r.failed.join("; ") || r.why);
  if (again) e.fwd += " (will retry)";
  await st.put("events", cur);
}

// ---------------------------------------------------------------- firmware updates
// One image, in 100 KB pieces. It is signed on your own PC (publish-firmware.js); the board checks the signature.
const FW_PIECE = 100 * 1024;
function newer(a, b) {
  const n = v => String(v).split(".").reduce((t, x) => t * 1000 + (parseInt(x, 10) || 0), 0);
  return !!b && n(a) > n(b);
}
async function fwUpload(st, req, url, now) {
  const v = url.searchParams.get("v") || "", sha = url.searchParams.get("sha") || "", sig = url.searchParams.get("sig") || "";
  if (!/^\d{1,3}\.\d{1,3}\.\d{1,3}$/.test(v) || !/^[0-9a-f]{64}$/.test(sha) || !/^[0-9a-f]{128,160}$/.test(sig)) return json({ error: "need v, sha and sig" }, 400);
  const data = new Uint8Array(await req.arrayBuffer());
  if (data.length < 100000 || data.length > 0x300000 || data[0] !== 0xe9) return json({ error: "that is not an ESP32 application image" }, 400);
  const got = [...new Uint8Array(await crypto.subtle.digest("SHA-256", data))].map(b => b.toString(16).padStart(2, "0")).join("");
  if (got !== sha) return json({ error: "the file arrived damaged" }, 400);
  const old = await st.get("fw");
  const pieces = Math.ceil(data.length / FW_PIECE);
  for (let i = 0; i < pieces; i++) await st.put(`fwp_${v}_${i}`, data.slice(i * FW_PIECE, (i + 1) * FW_PIECE));
  await st.put("fw", { v, sha, sig, size: data.length, pieces, at: now });
  await st.delete("fw_go");
  if (old && old.v !== v) for (let i = 0; i < old.pieces; i++) await st.delete(`fwp_${old.v}_${i}`);
  return json({ ok: true, v, size: data.length });
}
async function fwDownload(st, url) {
  const fw = await st.get("fw");
  if (!fw || url.searchParams.get("v") !== fw.v) return json({ error: "no such firmware" }, 404);
  let i = 0;
  const body = new ReadableStream({
    async pull(c) {
      if (i >= fw.pieces) return c.close();
      c.enqueue(new Uint8Array(await st.get(`fwp_${fw.v}_${i++}`)));
    },
  });
  const sized = body.pipeThrough(new FixedLengthStream(fw.size));   // sends content-length
  return new Response(sized, { headers: { "content-type": "application/octet-stream", "cache-control": "no-store" } });
}

// ---------------------------------------------------------------- device state object
export class Device {
  constructor(ctx, env) { this.ctx = ctx; this.env = env; }

  async fetch(req) {
    const url = new URL(req.url);
    const op = url.pathname.split("/").pop();
    const st = this.ctx.storage;
    const now = Math.floor(Date.now() / 1000);
    if (op.startsWith("app_")) return appOp(this, req, op, now);   // web app, internal only

    if (op === "create") {
      if (await st.get("keys") && url.searchParams.get("rotate") !== "1") return json({ error: "device exists; add ?rotate=1 to issue new keys" }, 409);
      const ingest = randKey("zin_"), device = randKey("zdv_");
      await st.put("keys", { ingest: await sha256(ingest), device: await sha256(device), at: now });
      return json({ ingest_key: ingest, device_key: device, note: "Shown once. Store them somewhere private." });
    }

    const keys = await st.get("keys");
    if (!keys) return json({ error: "unknown device" }, 404);
    const given = (req.headers.get("x-zirwos-key") || url.searchParams.get("key") || (req.headers.get("authorization") || "").replace(/^Bearer\s+/i, "")).trim();
    const roleOf = async k => {
      const h = k ? await sha256(k) : "";
      return h && safeEq(h, keys.device) ? "device" : h && safeEq(h, keys.ingest) ? "ingest" : null;
    };
    let role = await roleOf(given);
    // New keys are all lowercase; tolerate a phone/autocorrect capitalising the first letter.
    if (!role && given && given !== given.toLowerCase()) role = await roleOf(given.toLowerCase());
    const need = op === "poll" || op === "event" || op === "state" || (op === "fw" && req.method === "GET") ? "device" : "ingest";
    if (role !== need) return json({ error: "bad key" }, 401);
    if (op === "fw") return req.method === "POST" ? fwUpload(st, req, url, now) : fwDownload(st, url);

    let body = {};
    if (req.method === "POST") {
      const text = await req.text();
      if (text.length > 512 * 1024) return json({ error: "too large" }, 413);
      try { body = text ? JSON.parse(text) : {}; } catch { return json({ error: "body is not JSON" }, 400); }
    }

    switch (op) {
      case "calendar": {
        let list = Array.isArray(body) ? body : body.events ?? body.value ?? body.body?.value ?? [];
        if (!Array.isArray(list)) return json({ error: "expected events: [...]" }, 400);
        const cfgOwner = (await st.get("app_cfg"))?.owner, xOwner = await st.get("x_owner");
        const owner = cfgOwner || (typeof xOwner === "string" ? xOwner : "") || "Me";
        const events = list.map(e => normEvent(e && typeof e === "object" ? e : {}, owner)).filter(e => e.start && e.end && !e.cancelled && e.end > now - 3600)
          .sort((a, b) => a.start - b.start).slice(0, 60);
        const cal = { events, at: now };
        if ("oof" in body) cal.oof = !!body.oof;
        if (typeof body.oofMessage === "string") cal.oof = body.oofMessage.trim().length > 0;
        if (typeof body.note === "string") cal.note = body.note.slice(0, 40);
        await st.put("calendar", cal);
        await this.bump(st);
        return json({ ok: true, events: events.length, now: await this.compute(st, now) });
      }
      case "teams": {
        const a = String(body.availability ?? body.Availability ?? body.status ?? "").replace(/\s/g, "").toLowerCase();
        const act = String(body.activity ?? body.Activity ?? "").replace(/\s/g, "").toLowerCase();
        const mapped = TEAMS_MAP[act] === "ooo" ? "ooo" : TEAMS_MAP[a] ?? TEAMS_MAP[act];
        if (!mapped) {
          if (/unknown/.test(a)) return json({ ok: true, ignored: "PresenceUnknown" });
          return json({ error: `unknown availability "${a}"` }, 400);
        }
        const prevT = await st.get("teams");
        const activity = String(body.activity ?? body.Activity ?? "");
        const actAt = prevT && prevT.activity === activity && prevT.actAt && now - prevT.at < 15 * 60 ? prevT.actAt : now;
        await st.put("teams", { status: mapped, raw: body.availability ?? body.status, activity, actAt, at: now });
        await this.bump(st);
        return json({ ok: true, mapped, now: await this.compute(st, now) });
      }
      case "slack": {
        let s = null;
        const emoji = String(body.status_emoji || "");
        const text = String(body.status_text || "");
        if (/palm_tree|airplane|ooo|out of office|vacation|pto/i.test(emoji + " " + text)) s = "ooo";
        else if (/calendar|spiral_calendar|headphones|no_entry|red_circle|meeting|focus|busy/i.test(emoji + " " + text)) s = "busy";
        else if (body.presence === "away") s = "away";
        else if (body.presence === "active") s = "available";
        if (body.status && TEAMS_MAP[String(body.status).toLowerCase()]) s = TEAMS_MAP[String(body.status).toLowerCase()];
        if (!s) return json({ error: "nothing to map" }, 400);
        await st.put("slack", { status: s, text: text.slice(0, 40), at: now });
        await this.bump(st);
        return json({ ok: true, mapped: s, now: await this.compute(st, now) });
      }
      case "push": {
        if (body.status) {
          const s = TEAMS_MAP[String(body.status).replace(/\s/g, "").toLowerCase()] || ({ ooo: "ooo", out_of_office: "ooo" })[String(body.status).toLowerCase()];
          if (!s && body.status !== "clear") return json({ error: "status must be busy, away, available, ooo or clear" }, 400);
          if (body.status === "clear") await st.delete("manual");
          else await st.put("manual", { status: s, src: String(body.src || "Webhook").slice(0, 12), note: body.note ? String(body.note).slice(0, 40) : "", until: parseTime(body.until) || now + MANUAL_HOLD_S, at: now });
        }
        if (body.notify && typeof body.notify === "object") {
          const notes = (await st.get("notes")) || [];
          const seq = ((await st.get("noteSeq")) || 0) + 1;
          await st.put("noteSeq", seq);
          notes.unshift({ id: seq, src: String(body.notify.src || body.src || "App").slice(0, 12), from: String(body.notify.from || "").slice(0, 24), text: String(body.notify.text || "").slice(0, 80), at: now });
          await st.put("notes", notes.slice(0, NOTE_KEEP));
        }
        for (const k of ["weather", "owner", "tz"]) if (k in body) await st.put("x_" + k, body[k]);
        await this.bump(st);
        return json({ ok: true, now: await this.compute(st, now) });
      }
      case "event": {
        const isKnock = !!body && String(body.event || "").toLowerCase() === "knock";
        const nid = isKnock && body.nid ? String(body.nid).slice(0, 16) : "";
        const pre = await st.get(["knockNids", "knockRetry", "events", "knockSeq", "knocks"]);
        if (nid) {                                                   // the board re-sends until it hears back
          const seen = pre.get("knockNids") || [];
          if (seen.includes(nid)) return json({ ok: true, dup: true, fwd: pre.get("knockRetry") ? "pending" : "sent" });
          await st.put("knockNids", [nid, ...seen].slice(0, 20));
        }
        const evs = pre.get("events") || [];
        evs.unshift({ ...body, at: now });
        await st.put("events", evs.slice(0, 20));
        if (!isKnock) return json({ ok: true });
        const seq = (pre.get("knockSeq") || 0) + 1;                  // knock feed for GET /knocks
        await st.put("knockSeq", seq);
        const knocks = pre.get("knocks") || [];
        knocks.unshift({ id: seq, at: now, from: String(body.from || "").slice(0, 40), text: String(body.text || body.msg || "").slice(0, 120) });
        await st.put("knocks", knocks.slice(0, KNOCK_KEEP));
        if (body.test) return json({ ok: true, fwd: "test" });       // a "test": true knock only lands in the feed
        // Forward before answering, so the board can say whether it arrived. What fails is retried by alarm().
        const r = await forwardKnock(this.env, st, now);
        const retry = r.failed.filter(f => !/no address/.test(f)).map(f => f.split(":")[0]);
        if (retry.length) {
          await st.put("knockRetry", { at: now, want: retry, tries: 0, sent: r.sent });
          await st.setAlarm(Date.now() + KNOCK_RETRY_S[0] * 1000);
        }
        await noteForward(st, now, r, retry.length > 0);
        return json({ ok: true, fwd: retry.length ? "pending" : r.sent.length ? "sent" : "none" });
      }
      case "state": {     // the board reports what it is set to (2.0.0), so the app shows real values
        await st.put("dev_state", { at: now, settings: sanitizeDev(body.settings, {}) });
        const appCfg = await st.get("app_cfg");
        // Once the board has taken a web app change, stop sending it: otherwise the next change from the app
        // would drag the old values along and undo anything changed on the board since.
        if (appCfg?.dev?.v && +body.applied >= appCfg.dev.v) await st.put("app_cfg", { ...appCfg, dev: {} });
        return json({ ok: true });
      }
      case "poll": {
        // The board polls every few seconds, so this path reads everything in one round trip and writes as little as it can.
        const since = parseInt(url.searchParams.get("n") || "0", 10) || 0;
        const q = k => String(url.searchParams.get(k) || "").slice(0, 200);
        const fwv = q("fw").slice(0, 16);
        const pre = await st.get([...COMPUTE_KEYS, "lastPoll", "crash", "cmd_reboot", "notes", "fw", "fw_go", "cmd_fx"]);
        const lp = { at: now, fw: fwv, rssi: q("rssi"), up: +q("up") || 0, heap: +q("heap") || 0, reset: q("rr").slice(0, 20), safe: q("safe") === "1" };
        const prevLp = pre.get("lastPoll");
        // "Online" in the app means a check-in within 40 s; refreshing this every 20 s (or on a restart/version change) halves the writes.
        if (!prevLp || now - prevLp.at >= 20 || prevLp.fw !== lp.fw || prevLp.reset !== lp.reset || prevLp.safe !== lp.safe || lp.up < prevLp.up) await st.put("lastPoll", lp);
        if (q("crash")) {                                            // kept until the next, different crash
          const c = pre.get("crash");
          if (!c || c.text !== q("crash")) await st.put("crash", { at: now, fw: fwv, reset: q("rr").slice(0, 20), text: q("crash") });
        }
        let reboot = pre.get("cmd_reboot");
        if (reboot && (+q("rb") === reboot.id || now - reboot.at > 600)) { await st.delete("cmd_reboot"); reboot = null; }
        const out = await this.compute(st, now, pre);
        const notes = (pre.get("notes") || []).filter(n => n.id > since && now - n.at < 3600).reverse();
        const fw = pre.get("fw"), go = pre.get("fw_go");
        if (fw && newer(fw.v, fwv)) out.fw = { v: fw.v, size: fw.size, sha: fw.sha, sig: fw.sig, go: !!go && go.v === fw.v && now - go.at < 900 };
        else if (fw && go) await st.delete("fw_go");
        const show = pre.get("cmd_fx");                              // "Play" pressed in the web app
        if (show && now - show.id < 60) out.fx = show;
        if (reboot) out.reboot = reboot.id;
        const etag = '"' + (await sha256(JSON.stringify(out) + "|" + notes.map(n => n.id).join(","))).slice(0, 16) + '"';
        if (req.headers.get("if-none-match") === etag) return new Response(null, { status: 304, headers: { etag } });
        return json({ ...out, notes, t: now }, 200, { etag });
      }
      case "knocks": {
        const afterQ = url.searchParams.get("after");
        const useAck = afterQ == null || afterQ === "";
        const after = useAck ? ((await st.get("knockAck")) || 0) : (parseInt(afterQ, 10) || 0);
        const list = ((await st.get("knocks")) || []).filter(k => k.id > after && now - k.at < KNOCK_FRESH_S).sort((a, b) => a.id - b.id);
        if (useAck && list.length) await st.put("knockAck", list[list.length - 1].id);
        const appTz = (await st.get("app_cfg"))?.tz, xTz = await st.get("x_tz");
        let tz = (typeof xTz === "string" && xTz) || (typeof appTz === "string" && appTz) || "America/New_York";
        let fmt;
        try { fmt = new Intl.DateTimeFormat("en-US", { hour: "numeric", minute: "2-digit", timeZone: tz }); }
        catch { tz = "America/New_York"; fmt = new Intl.DateTimeFormat("en-US", { hour: "numeric", minute: "2-digit", timeZone: tz }); }
        const knocks = list.map(k => ({ ...k, iso: new Date(k.at * 1000).toISOString(), local: fmt.format(new Date(k.at * 1000)) }));
        let message = "";
        if (knocks.length === 1) {
          const k = knocks[0];
          message = `🚪 Someone knocked on your Zirwos Indicate at ${k.local}.` + (k.text ? ` — "${k.text}"` : "") + (k.from ? ` (${k.from})` : "");
        } else if (knocks.length > 1) {
          message = `🚪 ${knocks.length} knocks on your Zirwos Indicate (latest at ${knocks[knocks.length - 1].local}).`;
        }
        return json({ count: knocks.length, last: (await st.get("knockSeq")) || 0, tz, knocks, message });
      }
      case "debug": {
        const all = await st.list();
        const o = {};
        for (const [k, v] of all) if (k !== "keys" && k !== "app_knock_urls" && !k.startsWith("fwp_")) o[k] = v;
        return json({ now, computed: await this.compute(st, now), stored: o });
      }
    }
    return json({ error: "not found" }, 404);
  }

  async bump(st) { await st.put("rev", ((await st.get("rev")) || 0) + 1); }

  // Knock destinations that failed: try again after 30 s, 2 min, 5 min and 15 min, only those.
  async alarm() {
    const st = this.ctx.storage, now = Math.floor(Date.now() / 1000);
    const job = await st.get("knockRetry");
    if (!job) return;
    const r = await forwardKnock(this.env, st, job.at, { only: job.want });
    const sent = [...new Set([...job.sent, ...r.sent])];
    const left = job.want.filter(k => !r.sent.includes(k));
    const tries = job.tries + 1;
    const again = left.length > 0 && tries < KNOCK_RETRY_S.length && now - job.at < 3600;
    if (again) { await st.put("knockRetry", { ...job, want: left, sent, tries }); await st.setAlarm(Date.now() + KNOCK_RETRY_S[tries] * 1000); }
    else await st.delete("knockRetry");
    await noteForward(st, job.at, { sent, failed: left.length ? r.failed : [], why: r.why }, again);
  }

  // What the device should show at time `now`. Highest wins:
  //   1. a /push status still inside its hold     2. Out of office (Teams, calendar all-day OOF, auto-reply)
  //   3. fresh Teams presence                     4. Slack status          5. calendar
  async compute(st, now, pre) {
    pre = pre || await st.get(COMPUTE_KEYS);         // one storage round trip for everything below
    const appCfg = pre.get("app_cfg");               // settings saved in the web app
    if (appCfg) return computeWithConfig(st, now, appCfg, pre);
    const manual = pre.get("manual"), teams = pre.get("teams"), slack = pre.get("slack"), cal = pre.get("calendar");
    const out = { status: null, src: null, note: "", meeting: null, next: null };

    let curEv = null, nextEv = null, calStatus = null;
    if (cal && now - cal.at < CALENDAR_FRESH_S) {
      for (const e of cal.events) {
        if (e.showAs === "free" || e.showAs === "workingelsewhere") continue;
        if (e.start <= now && now < e.end) {
          if (e.allDay && e.showAs === "oof") { calStatus = "ooo"; continue; }
          if (!e.allDay && (!curEv || e.start > curEv.start)) curEv = e;
        } else if (e.start > now && !e.allDay && !nextEv) nextEv = e;
      }
      if (!calStatus && curEv) calStatus = curEv.showAs === "oof" ? "ooo" : curEv.showAs === "away" ? "away" : "busy";
      if (!calStatus && cal.oof) calStatus = "ooo";
      if (!calStatus) calStatus = "available";
      out.agenda = agendaOut(cal, now, false);
      if (curEv) out.meeting = meetingOut(curEv);
      if (nextEv && nextEv.start - now < 12 * 3600) out.next = { title: nextEv.title, via: nextEv.via, start: nextEv.start, end: nextEv.end };
    }
    const teamsFresh = teams && now - teams.at < PRESENCE_FRESH_S;
    const slackFresh = slack && now - slack.at < 2 * 3600;

    if (manual && now < manual.until) { out.status = manual.status; out.src = manual.src; out.note = manual.note; }
    else if (teamsFresh && teams.status === "ooo" || calStatus === "ooo") { out.status = "ooo"; out.src = teamsFresh && teams.status === "ooo" ? "Teams" : "Outlook"; out.note = cal?.note || ""; }
    else if (teamsFresh) Object.assign(out, { status: teams.status, src: "Teams" });
    else if (slackFresh) Object.assign(out, { status: slack.status, src: "Slack", note: slack.text });
    else if (calStatus) { out.status = calStatus; out.src = "Outlook"; }

    if (out.status === "available") out.note = "";
    if (!out.status) delete out.status, delete out.src;
    else out.demo = false;
    addAct(out, teamsFresh ? teams : null, curEv, manual && now < manual.until);
    const wx = pre.get("x_weather"); if (wx) out.weather = wx;
    oooBackOut(out, cal && now - cal.at < CALENDAR_FRESH_S ? cal : null, manual && now < manual.until ? manual : null, now, "America/Los_Angeles");
    return out;
  }
}

// ---------------------------------------------------------------- router
// The setup web app (app.html) is served at / and /setup. It talks to the Indicate over
// Web Serial or Web Bluetooth and to this relay's API; keys are sent in headers, never cookies,
// so the API allows any origin (lets the page also run from a local copy).
const CORS = {
  "access-control-allow-origin": "*",
  "access-control-allow-methods": "GET, POST, OPTIONS",
  "access-control-allow-headers": "content-type, x-zirwos-key, x-zirwos-admin, authorization, if-none-match",
  "access-control-expose-headers": "etag",
  "access-control-max-age": "86400",
};
const APP_HEADERS = {
  "content-type": "text/html; charset=utf-8",
  "cache-control": "no-cache",
  "x-content-type-options": "nosniff",
  "referrer-policy": "no-referrer",
  "content-security-policy": "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; connect-src https: http://localhost:* http://127.0.0.1:*; base-uri 'none'; form-action 'none'; frame-ancestors 'none'",
};

export default {
  async fetch(req, env) {
    const res = await route(req, env);
    if (!new URL(req.url).pathname.startsWith("/v1/")) return res;
    const h = new Headers(res.headers);
    for (const [k, v] of Object.entries(CORS)) h.set(k, v);
    return new Response(res.body, { status: res.status, statusText: res.statusText, headers: h });
  },
};

let SETUP_ETAG = "";
async function route(req, env) {
    const url = new URL(req.url);
    const p = url.pathname.replace(/\/+$/, "");
    if (req.method === "OPTIONS") return new Response(null, { status: 204 });
    if ((p === "" || p === "/setup") && (req.method === "GET" || req.method === "HEAD")) {
      SETUP_ETAG = SETUP_ETAG || '"' + (await sha256(APP_HTML)).slice(0, 20) + '"';
      const headers = { ...APP_HEADERS, etag: SETUP_ETAG };
      if ((req.headers.get("if-none-match") || "").includes(SETUP_ETAG)) return new Response(null, { status: 304, headers });
      return new Response(req.method === "HEAD" ? null : APP_HTML, { headers });
    }
    if (p === "/health") return json({ ok: true, service: "zirwos-indicate-relay", v: 1 });
    if (p === "/app" || p.startsWith("/app/") || p.startsWith("/v1/app/")) return handleApp(req, env, url, p);

    let m = p.match(/^\/v1\/admin\/devices\/([a-z0-9-]{3,40})$/i);
    if (m && req.method === "POST") {
      const k = req.headers.get("x-zirwos-admin") || "";
      if (!env.ADMIN_KEY || !k || !safeEq(await sha256(k), await sha256(env.ADMIN_KEY))) return json({ error: "bad admin key" }, 401);
      const stub = env.DEVICE.get(env.DEVICE.idFromName(m[1].toLowerCase()));
      return stub.fetch(new Request(`https://do/create${url.search}`, { method: "POST" }));
    }

    m = p.match(/^\/v1\/d\/([a-z0-9-]{3,40})\/(calendar|teams|push|slack|poll|event|state|debug|knocks|fw)$/i);
    if (!m) return json({ error: "not found" }, 404);
    const [, id, op] = m;
    const writes = ["calendar", "teams", "push", "slack", "event", "state"];
    // Power Automate's HTTP action with "Allow chunking" on starts a chunked-upload handshake we don't speak.
    if (/chunked/i.test(req.headers.get("x-ms-transfer-mode") || ""))
      return json({ error: "Turn off 'Allow chunking' in the HTTP step's Settings, then run the flow again." }, 400);
    if (writes.includes(op) && req.method !== "POST") return json({ error: "use POST" }, 405);
    if (!writes.includes(op) && req.method !== "GET" && !(op === "fw" && req.method === "POST")) return json({ error: "use GET" }, 405);
    const stub = env.DEVICE.get(env.DEVICE.idFromName(id.toLowerCase()));
    return stub.fetch(new Request(`https://do/${op}${url.search}`, { method: req.method, headers: req.headers, body: req.method === "POST" ? req.body : undefined }));
}
