// Zirwos Indicate configuration web app (served by the relay Worker).
//
//   GET  /app                         the app (one page)
//   POST /v1/app/login                {password}  -> session cookie
//   POST /v1/app/logout
//   GET  /v1/app/d/:id/overview       config, what the light shows, sources, device health
//   POST /v1/app/d/:id/config         save settings (sources, rules, name, time zone)
//   POST /v1/app/d/:id/status         {status, note, minutes} or {status:"clear"}
//   POST /v1/app/d/:id/notify         {text, from}  test notification
//   POST /v1/app/d/:id/rotate         {which:"ingest"|"device"}  new key, shown once
//
// Sign-in: the APP_PASSWORD Worker secret (set from your PC with `wrangler secret put`).
// Sessions are HMAC-signed cookies (HttpOnly, Secure, SameSite=Strict); every write also needs
// the x-zirwos-app header, so another site can't post on your behalf. Ten wrong passwords from
// one address lock sign-in from it for 15 minutes.
//
// Storage added to the Device object uses the "app_" prefix only (app_cfg). Rotation rewrites the
// one hash in "keys" the same way /v1/admin/devices/:id?rotate=1 does.

import { UI_HTML } from "./app_ui.js";

const SESSION_S = 14 * 24 * 3600;
const LOCK_AFTER = 10, LOCK_S = 15 * 60;
const enc = new TextEncoder();

const STATUSES = ["busy", "away", "available", "ooo"];
const SOURCES = ["teams", "slack", "calendar", "webhook"];
const ORDERABLE = ["teams", "slack", "calendar"];

export const TZ_LIST = [
  ["America/Los_Angeles", "Pacific (Los Angeles)", "PST8PDT,M3.2.0,M11.1.0"],
  ["America/Denver", "Mountain (Denver)", "MST7MDT,M3.2.0,M11.1.0"],
  ["America/Phoenix", "Arizona (Phoenix)", "MST7"],
  ["America/Chicago", "Central (Chicago)", "CST6CDT,M3.2.0,M11.1.0"],
  ["America/New_York", "Eastern (New York)", "EST5EDT,M3.2.0,M11.1.0"],
  ["America/Halifax", "Atlantic (Halifax)", "AST4ADT,M3.2.0,M11.1.0"],
  ["America/Anchorage", "Alaska (Anchorage)", "AKST9AKDT,M3.2.0,M11.1.0"],
  ["Pacific/Honolulu", "Hawaii (Honolulu)", "HST10"],
  ["America/Sao_Paulo", "Brasília (São Paulo)", "<-03>3"],
  ["UTC", "UTC", "UTC0"],
  ["Europe/London", "UK (London)", "GMT0BST,M3.5.0/1,M10.5.0"],
  ["Europe/Paris", "Central Europe (Paris, Berlin)", "CET-1CEST,M3.5.0,M10.5.0/3"],
  ["Europe/Athens", "Eastern Europe (Athens)", "EET-2EEST,M3.5.0/3,M10.5.0/4"],
  ["Asia/Dubai", "Gulf (Dubai)", "<+04>-4"],
  ["Asia/Karachi", "Pakistan (Karachi)", "PKT-5"],
  ["Asia/Kolkata", "India (Kolkata)", "IST-5:30"],
  ["Asia/Singapore", "Singapore", "<+08>-8"],
  ["Asia/Shanghai", "China (Shanghai)", "CST-8"],
  ["Asia/Tokyo", "Japan (Tokyo)", "JST-9"],
  ["Australia/Sydney", "Australia East (Sydney)", "AEST-10AEDT,M10.1.0,M4.1.0/3"],
  ["Pacific/Auckland", "New Zealand (Auckland)", "NZST-12NZDT,M9.5.0,M4.1.0/3"],
];

export const DEFAULT_CFG = {
  owner: "",
  tz: "America/Los_Angeles",
  sources: { teams: true, slack: true, calendar: true, webhook: true },
  order: ["teams", "slack", "calendar"],
  teamsOffline: "calendar",      // Teams "Offline": follow the calendar | away
  teamsAway: "away",             // Teams "Away / Be right back": away | available
  tentative: "busy",             // tentative meetings: busy | free
  holdMinutes: 60,               // how long a status set here or by a webhook holds
  work: { on: false, days: [1, 2, 3, 4, 5], start: "09:00", end: "17:00", outside: "away", note: "Off work" },
  knock: { teams: true, slack: false, phone: false },   // where a knock is sent (addresses are Worker secrets)
  dev: {},                       // on-device settings sent to the Indicate (sparse: only what was set here)
};

// ------------------------------------------------------------------ small helpers
async function sha256hex(s) {
  const d = await crypto.subtle.digest("SHA-256", enc.encode(s));
  return [...new Uint8Array(d)].map(b => b.toString(16).padStart(2, "0")).join("");
}
function safeEq(a, b) {
  if (a.length !== b.length) return false;
  let r = 0;
  for (let i = 0; i < a.length; i++) r |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return r === 0;
}
// Unambiguous lowercase alphabet (no i, l, o, 0, 1) so keys survive retyping from the screen.
const KEY_ALPHABET = "abcdefghjkmnpqrstuvwxyz23456789";
function randKey(prefix) {
  const b = crypto.getRandomValues(new Uint8Array(28));
  let s = "";
  for (const x of b) s += KEY_ALPHABET[x % KEY_ALPHABET.length];
  return prefix + s;
}
const SEC_HEADERS = {
  "cache-control": "no-store",
  "x-content-type-options": "nosniff",
  "referrer-policy": "no-referrer",
  "x-frame-options": "DENY",
};
const json = (o, status = 200, extra = {}) =>
  new Response(JSON.stringify(o), { status, headers: { "content-type": "application/json", ...SEC_HEADERS, ...extra } });

async function hmac(keyStr, msg) {
  const key = await crypto.subtle.importKey("raw", enc.encode(keyStr), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const sig = await crypto.subtle.sign("HMAC", key, enc.encode(msg));
  return btoa(String.fromCharCode(...new Uint8Array(sig))).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}
// Changing APP_PASSWORD signs everyone out, because it is part of the signing key.
const sessionKey = env => "zirwos-app-session|" + (env.APP_SESSION_SECRET || "") + "|" + env.APP_PASSWORD;

async function makeSession(env) {
  const exp = Math.floor(Date.now() / 1000) + SESSION_S;
  return `${exp}.${await hmac(sessionKey(env), "s|" + exp)}`;
}
async function checkSession(req, env) {
  const c = req.headers.get("cookie") || "";
  const m = c.match(/(?:^|;\s*)zi_s=([0-9]+)\.([A-Za-z0-9_-]+)/);
  if (!m || !env.APP_PASSWORD) return false;
  if (parseInt(m[1], 10) < Date.now() / 1000) return false;
  return safeEq(m[2], await hmac(sessionKey(env), "s|" + m[1]));
}
const cookie = (v, maxAge) => `zi_s=${v}; Path=/; HttpOnly; Secure; SameSite=Strict; Max-Age=${maxAge}`;

function hm(s) {   // "09:30" -> minutes
  const m = /^(\d{1,2}):(\d{2})$/.exec(String(s || ""));
  if (!m) return null;
  const h = +m[1], mi = +m[2];
  return h < 24 && mi < 60 ? h * 60 + mi : null;
}
function localParts(now, tz) {
  try {
    const f = new Intl.DateTimeFormat("en-US", { timeZone: tz, weekday: "short", hour: "2-digit", minute: "2-digit", hourCycle: "h23" });
    const p = Object.fromEntries(f.formatToParts(new Date(now * 1000)).map(x => [x.type, x.value]));
    const day = ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"].indexOf(p.weekday);
    return { day, min: (+p.hour % 24) * 60 + +p.minute };
  } catch { return null; }
}
export function inWorkHours(cfg, now) {
  const w = cfg.work;
  if (!w || !w.on) return true;
  const lp = localParts(now, cfg.tz);
  if (!lp) return true;
  const s = hm(w.start), e = hm(w.end);
  if (s == null || e == null) return true;
  if (s <= e) return w.days.includes(lp.day) && lp.min >= s && lp.min < e;
  // overnight shift, e.g. 22:00-06:00: the morning part belongs to the previous day
  if (lp.min >= s) return w.days.includes(lp.day);
  if (lp.min < e) return w.days.includes((lp.day + 6) % 7);
  return false;
}

// On-device settings (brightness, lamp colours, office hours, screensaver, lock, titles). Sparse on purpose:
// a field the web app never set is left alone on the device. Same names as the USB/Bluetooth commands.
export function sanitizeDev(i, prev) {
  const d = structuredClone(prev && typeof prev === "object" ? prev : {});
  if (!i || typeof i !== "object") return d;
  if (i.brightness != null && Number.isFinite(+i.brightness)) d.brightness = Math.min(100, Math.max(5, Math.round(+i.brightness)));
  if (i.colors && typeof i.colors === "object") {
    d.colors = d.colors || {};
    for (const k of ["red", "amber", "green"]) if (typeof i.colors[k] === "string" && /^#[0-9a-fA-F]{6}$/.test(i.colors[k])) d.colors[k] = i.colors[k].toLowerCase();
  }
  if (i.saver && typeof i.saver === "object" && typeof i.saver.rotate === "boolean") d.saver = { rotate: i.saver.rotate };
  if (i.hours && typeof i.hours === "object") {
    const h = (d.hours = d.hours || {}), w = i.hours;
    if (typeof w.on === "boolean") h.on = w.on;
    if (Array.isArray(w.days)) h.days = [...new Set(w.days.map(Number).filter(x => x >= 0 && x <= 6))].sort();
    if (hm(w.start) != null) h.start = w.start;
    if (hm(w.end) != null) h.end = w.end;
  }
  if (typeof i.lock === "boolean") d.lock = i.lock;
  if (typeof i.titles === "boolean") d.titles = i.titles;
  if (typeof i.holidays === "boolean") d.holidays = i.holidays;
  if (typeof i.flip === "boolean") d.flip = i.flip;   // screen turned 180 degrees (firmware 2.2.0+)
  if (i.ooo_msg && typeof i.ooo_msg === "object") {   // the two lines under Out of office (firmware 2.1.3+)
    const clean = (s, n) => String(s).replace(/[\u0000-\u001f\u007f]/g, "").trim().slice(0, n);
    const o = (d.ooo_msg = d.ooo_msg || {});
    if (typeof i.ooo_msg.label === "string") o.label = clean(i.ooo_msg.label, 39);
    if (typeof i.ooo_msg.text === "string") o.text = clean(i.ooo_msg.text, 47);
  }
  if (Number.isFinite(+i.v)) d.v = Math.round(+i.v);
  return d;
}

// Clean whatever the browser sent into a valid config.
export function sanitizeCfg(inp, prev) {
  const c = structuredClone(prev || DEFAULT_CFG);
  const i = inp && typeof inp === "object" ? inp : {};
  if (typeof i.owner === "string") c.owner = i.owner.replace(/[\u0000-\u001f"\\]/g, "").trim().slice(0, 23);
  if (typeof i.tz === "string" && TZ_LIST.some(t => t[0] === i.tz)) c.tz = i.tz;
  if (i.sources && typeof i.sources === "object") for (const s of SOURCES) if (s in i.sources) c.sources[s] = !!i.sources[s];
  if (Array.isArray(i.order)) {
    const o = i.order.filter((x, k, a) => ORDERABLE.includes(x) && a.indexOf(x) === k);
    for (const x of ORDERABLE) if (!o.includes(x)) o.push(x);
    c.order = o;
  }
  if (["calendar", "away"].includes(i.teamsOffline)) c.teamsOffline = i.teamsOffline;
  if (["away", "available"].includes(i.teamsAway)) c.teamsAway = i.teamsAway;
  if (["busy", "free"].includes(i.tentative)) c.tentative = i.tentative;
  if (Number.isFinite(+i.holdMinutes)) c.holdMinutes = Math.min(720, Math.max(5, Math.round(+i.holdMinutes)));
  if (i.work && typeof i.work === "object") {
    const w = i.work;
    if ("on" in w) c.work.on = !!w.on;
    if (Array.isArray(w.days)) c.work.days = [...new Set(w.days.map(Number).filter(d => d >= 0 && d <= 6))].sort();
    if (hm(w.start) != null) c.work.start = w.start;
    if (hm(w.end) != null) c.work.end = w.end;
    if (["away", "ooo", "available"].includes(w.outside)) c.work.outside = w.outside;
    if (typeof w.note === "string") c.work.note = w.note.replace(/[\u0000-\u001f]/g, "").trim().slice(0, 30);
  }
  if (i.knock && typeof i.knock === "object") for (const k of ["teams", "slack", "phone"]) if (typeof i.knock[k] === "boolean") c.knock[k] = i.knock[k];
  if ("dev" in i) c.dev = sanitizeDev(i.dev, c.dev);
  return c;
}

// ------------------------------------------------------------------ what the light shows, with settings
// Same rules as Device.compute() in worker.js, plus the settings saved in the app:
//   1. a status set here or by a webhook, inside its hold      2. Out of office (Teams or calendar)
//   3. outside work hours (if on)                              4. Teams / Slack / calendar in the chosen order
// Current meeting as sent to the device; "with" is a first name only (never an address).
// The day's events for the device's Agenda screen (tap the "Next on calendar" card). The relay has no
// time zone for the device, so it sends a window around now and the device picks out "today" itself.
export function agendaOut(cal, now, tentativeFree) {
  if (!cal || !Array.isArray(cal.events)) return [];
  const out = [];
  for (const e of cal.events) {
    if (e.allDay || e.cancelled || e.showAs === "free" || e.showAs === "workingelsewhere") continue;
    if (e.showAs === "tentative" && tentativeFree) continue;
    if (e.end <= now - 14 * 3600 || e.start >= now + 76 * 3600) continue;
    out.push({ title: e.title, via: e.via, start: e.start, end: e.end });
    if (out.length >= 30) break;
  }
  return out;
}
// When an out-of-office status ends, for the screen ("Back Monday"). back = a calendar date (all-day OOF blocks, joined
// when consecutive; all-day dates are floating, so the date is read as written); back_at = an exact time (same-day end).
export function oooBackOut(out, cal, manual, now, tz) {
  if (out.status !== "ooo") return;
  const ymd = t => { try { return new Intl.DateTimeFormat("sv-SE", { timeZone: tz || "America/Los_Angeles", year: "numeric", month: "2-digit", day: "2-digit" }).format(new Date(t * 1000)); } catch { return ""; } };
  if (manual && now < manual.until && out.src === manual.src) {
    if (ymd(manual.until) === ymd(now)) out.back_at = manual.until; else out.back = ymd(manual.until);
    return;
  }
  const oof = ((cal && cal.events) || []).filter(e => e.showAs === "oof" && !e.cancelled);
  const timed = oof.filter(e => !e.allDay && e.start <= now && now < e.end).sort((a, b) => b.end - a.end)[0];
  if (timed) { out.back_at = timed.end; return; }
  let end = 0;
  for (const e of oof) if (e.allDay && e.start <= now && now < e.end && e.end > end) end = e.end;
  if (!end) return;
  for (let moved = true, n = 0; moved && n < 30; n++) {
    moved = false;
    for (const e of oof) if (e.allDay && e.start <= end && e.end > end) { end = e.end; moved = true; }
  }
  out.back = new Date(end * 1000).toISOString().slice(0, 10);
}
export function meetingOut(e) {
  const m = { title: e.title, via: e.via, start: e.start, end: e.end };
  if (e.with) m.with = e.with;
  return m;
}
// Adds "act" (call | meeting | presenting | focus) and, for Teams activity, "act_since" when the light is Busy.
// The device turns "meeting" on an online meeting into "in a call". Not added while a set status holds.
export function addAct(out, teams, curEv, held) {
  if (out.status !== "busy" || held) return;
  const a = teams ? String(teams.activity || "").replace(/\s/g, "").toLowerCase() : "";
  let act = null;
  if (a === "inacall" || a === "inaconferencecall") act = "call";
  else if (a === "presenting") act = "presenting";
  else if (a === "focusing") act = "focus";
  else if (a === "inameeting" || curEv) act = "meeting";
  if (!act) return;
  out.act = act;
  if (teams && a && teams.actAt) out.act_since = teams.actAt;
}

// Everything compute() reads, fetched in one storage round trip (st.get([...]) returns a Map).
export const COMPUTE_KEYS = ["app_cfg", "manual", "teams", "slack", "calendar", "x_weather"];

export async function computeWithConfig(st, now, cfgIn, pre) {
  const cfg = sanitizeCfg(cfgIn);
  const PRESENCE_FRESH_S = 5 * 60, CALENDAR_FRESH_S = 26 * 3600;
  pre = pre || await st.get(COMPUTE_KEYS);
  const manual = pre.get("manual"), teams = pre.get("teams"), slack = pre.get("slack"), cal = pre.get("calendar");
  const out = { status: null, src: null, note: "", meeting: null, next: null };
  const on = cfg.sources;

  let curEv = null, nextEv = null, calStatus = null;
  if (on.calendar && cal && now - cal.at < CALENDAR_FRESH_S) {
    for (const e of cal.events) {
      if (e.showAs === "free" || e.showAs === "workingelsewhere") continue;
      if (e.showAs === "tentative" && cfg.tentative === "free") continue;
      if (e.start <= now && now < e.end) {
        if (e.allDay && e.showAs === "oof") { calStatus = "ooo"; continue; }
        if (!e.allDay && (!curEv || e.start > curEv.start)) curEv = e;
      } else if (e.start > now && !e.allDay && !nextEv) nextEv = e;
    }
    if (!calStatus && curEv) calStatus = curEv.showAs === "oof" ? "ooo" : curEv.showAs === "away" ? "away" : "busy";
    if (!calStatus && cal.oof) calStatus = "ooo";
    if (!calStatus) calStatus = "available";
    out.agenda = agendaOut(cal, now, cfg.tentative === "free");
    if (curEv) out.meeting = meetingOut(curEv);
    if (nextEv && nextEv.start - now < 12 * 3600) out.next = { title: nextEv.title, via: nextEv.via, start: nextEv.start, end: nextEv.end };
  }

  let teamsStatus = null;
  if (on.teams && teams && now - teams.at < PRESENCE_FRESH_S) {
    const raw = String(teams.raw || "").replace(/\s/g, "").toLowerCase();
    teamsStatus = teams.status;
    if (raw === "offline" && cfg.teamsOffline === "calendar") teamsStatus = null;
    else if (teamsStatus === "away" && cfg.teamsAway === "available") teamsStatus = "available";
  }
  const slackOk = on.slack && slack && now - slack.at < 2 * 3600;
  const manualOk = on.webhook && manual && now < manual.until;

  if (manualOk) Object.assign(out, { status: manual.status, src: manual.src, note: manual.note });
  else if (teamsStatus === "ooo" || calStatus === "ooo") Object.assign(out, { status: "ooo", src: teamsStatus === "ooo" ? "Teams" : "Outlook", note: cal?.note || "" });
  else if (!inWorkHours(cfg, now)) Object.assign(out, { status: cfg.work.outside, src: "Hours", note: cfg.work.note || "" });
  else {
    for (const s of cfg.order) {
      if (s === "teams" && teamsStatus) { Object.assign(out, { status: teamsStatus, src: "Teams" }); break; }
      if (s === "slack" && slackOk) { Object.assign(out, { status: slack.status, src: "Slack", note: slack.text }); break; }
      if (s === "calendar" && calStatus) { Object.assign(out, { status: calStatus, src: "Outlook" }); break; }
    }
  }

  if (out.status === "available") out.note = "";
  if (!out.status) delete out.status, delete out.src;
  else out.demo = false;
  addAct(out, teamsStatus && out.src === "Teams" ? teams : null, curEv, manualOk || out.src === "Hours");
  const wx = pre.get("x_weather"); if (wx) out.weather = wx;
  oooBackOut(out, on.calendar && cal && now - cal.at < CALENDAR_FRESH_S ? cal : null, manualOk ? manual : null, now, cfg.tz);
  // On-device settings ride along on every answer; the device applies them once per version (dev.v).
  if (cfg.dev && cfg.dev.v) out.settings = cfg.dev;
  // Name and time zone go to the device for 15 min after a change (the device saves them).
  if (cfgIn.at && now - cfgIn.at < 15 * 60) {
    if (cfg.owner) out.owner = cfg.owner;
    const tz = TZ_LIST.find(t => t[0] === cfg.tz);
    if (tz) out.tz = tz[2];
  }
  return out;
}

// ------------------------------------------------------------------ knock -> where you chose
// Destinations (any combination, chosen in the web app: cfg.knock). Each address is a Worker secret, never stored in the app:
//   teams  KNOCK_WEBHOOK  Power Automate "When a Teams webhook request is received" flow URL (Adaptive Card)
//   slack  KNOCK_SLACK    Slack incoming-webhook URL
//   phone  KNOCK_NTFY     ntfy topic URL, e.g. https://ntfy.sh/your-private-topic (push to the ntfy app)
// Never throws; returns { sent: [names], failed: ["name: why"], why? }.
const KNOCK_SECRET = { teams: "KNOCK_WEBHOOK", slack: "KNOCK_SLACK", phone: "KNOCK_NTFY" };
// Addresses are saved from the web app into this Device object (key app_knock_urls, never sent back to the browser);
// a Worker secret of the name above still works as a fallback.
const KNOCK_HOSTS = { teams: /(^|\.)(logic\.azure\.com|powerplatform\.com|office\.com|webhook\.office\.com)$/i, slack: /^hooks\.slack\.com$/i, phone: null };
const knockUrl = (env, urls, k) => urls[k] || env[KNOCK_SECRET[k]] || "";
export async function knockSet(env, st, preUrls) {
  const urls = preUrls || (await st.get("app_knock_urls")) || {};
  return Object.fromEntries(Object.keys(KNOCK_SECRET).map(k => {
    const u = knockUrl(env, urls, k); let host = "";
    try { host = new URL(u).hostname; } catch {}
    return [k, u ? { set: true, host, saved: !!urls[k] } : { set: false }];
  }));
}
export async function forwardKnock(env, st, now, test = false) {   // test: true, or {only:[names]} for a retry
  const urls = (await st.get("app_knock_urls")) || {};
  const only = test && typeof test === "object" ? test.only : null;
  if (only) test = false;
  const last = (await st.get("knock_fwd")) || 0;
  if (!test && !only && now - last < 60) return { sent: [], failed: [], why: "repeat within a minute" };
  const cfg = sanitizeCfg((await st.get("app_cfg")) || {}, null);
  const want = Object.keys(KNOCK_SECRET).filter(k => cfg.knock[k] && (!only || only.includes(k)));
  if (!want.length) return { sent: [], failed: [], why: "no knock destination is switched on" };
  let when = "";
  try { when = new Intl.DateTimeFormat("en-US", { hour: "numeric", minute: "2-digit", timeZone: cfg.tz }).format(new Date(now * 1000)); } catch {}
  const title = test ? "Test knock from the Indicate web app" : "Someone knocked on your Indicate";
  const line = (test ? "This is only a test." : "A visitor tapped Knock on the screen") + (when ? (test ? " Sent " : " at ") + when : "") + ".";
  const post = async (url, headers, body) => {
    const r = await fetch(url, { method: "POST", headers, body, signal: AbortSignal.timeout(8000) });
    if (!r.ok) throw new Error("answered " + r.status);
  };
  const jobs = {
    teams: () => post(knockUrl(env, urls, "teams"), { "content-type": "application/json" }, JSON.stringify({ type: "message", attachments: [{ contentType: "application/vnd.microsoft.card.adaptive", contentUrl: null, content: {
      $schema: "http://adaptivecards.io/schemas/adaptive-card.json", type: "AdaptiveCard", version: "1.4",
      body: [{ type: "TextBlock", text: title, weight: "Bolder", size: "Medium", wrap: true }, { type: "TextBlock", text: line, wrap: true, spacing: "Small" }] } }] })),
    slack: () => post(knockUrl(env, urls, "slack"), { "content-type": "application/json" }, JSON.stringify({ text: ":door: *" + title + "*\n" + line })),
    phone: () => post(knockUrl(env, urls, "phone"), { "content-type": "text/plain", "Title": title, "Priority": "high", "Tags": "door" }, line),
  };
  const out = { sent: [], failed: [] };
  await Promise.all(want.map(async k => {
    if (!knockUrl(env, urls, k)) { out.failed.push(k + ": no address saved yet"); return; }
    try { await jobs[k](); out.sent.push(k); } catch (e) { out.failed.push(k + ": " + (e && e.message && e.message.startsWith("answered") ? e.message : "couldn't reach it")); }
  }));
  if (out.sent.length) await st.put("knock_fwd", now);
  return out;
}

// ------------------------------------------------------------------ operations inside the Device object
// Called from Device.fetch() for internal ops named app_*. The public router never forwards app_*.
export async function appOp(dev, req, op, now) {
  const st = dev.ctx.storage;
  let body = {};
  if (req.method === "POST") { try { body = await req.json(); } catch { body = {}; } }

  if (op === "app_auth") {   // login throttle, kept in its own object "_app-auth"
    const k = "app_fail_" + String(body.ip || "?").slice(0, 64);
    const f = (await st.get(k)) || { n: 0, at: 0 };
    if (body.check) return json({ locked: f.n >= LOCK_AFTER && now - f.at < LOCK_S, wait: Math.max(0, LOCK_S - (now - f.at)) });
    if (body.ok) { await st.delete(k); return json({ ok: true }); }
    const n = now - f.at > LOCK_S ? 1 : f.n + 1;
    await st.put(k, { n, at: now });
    return json({ n });
  }

  const keys = await st.get("keys");
  if (!keys) return json({ error: "unknown device" }, 404);
  const prev = (await st.get("app_cfg")) || null;
  const cfg = sanitizeCfg(prev || {}, null);

  switch (op) {
    case "app_overview": {
      // One storage round trip for the whole page (it is fetched every 15 s while the app is open).
      const pre = await st.get([...COMPUTE_KEYS, "lastPoll", "events", "notes", "dev_state", "crash", "fw", "fw_go", "cmd_reboot", "app_knock_urls"]);
      const teams = pre.get("teams"), slack = pre.get("slack"), cal = pre.get("calendar"), manual = pre.get("manual");
      const events = pre.get("events"), notes = pre.get("notes"), f = pre.get("fw");
      const computed = await dev.compute(st, now, pre);
      return json({
        now, cfg, configured: !!prev, keysAt: keys.at || 0, ingestAt: keys.ingestAt || keys.at || 0, deviceAt: keys.deviceAt || keys.at || 0,
        computed, lastPoll: pre.get("lastPoll") || null,
        devState: pre.get("dev_state") || null,
        crash: pre.get("crash") || null,
        firmware: f ? { v: f.v, size: f.size, at: f.at } : null,
        updating: !!pre.get("fw_go"), restarting: !!pre.get("cmd_reboot"),
        sources: {
          teams: teams ? { status: teams.status, raw: teams.raw, activity: teams.activity, at: teams.at } : null,
          slack: slack ? { status: slack.status, text: slack.text, at: slack.at } : null,
          calendar: cal ? { at: cal.at, count: (cal.events || []).length, oof: !!cal.oof, upcoming: (cal.events || []).filter(e => e.end > now).slice(0, 5).map(e => ({ title: e.title, start: e.start, end: e.end, showAs: e.showAs, allDay: e.allDay })) } : null,
          manual: manual ? { status: manual.status, src: manual.src, note: manual.note, until: manual.until, at: manual.at } : null,
        },
        events: (events || []).slice(0, 10),
        notes: (notes || []).slice(0, 5),
        tzList: TZ_LIST.map(t => [t[0], t[1]]),
        knockSet: await knockSet(dev.env, st, pre.get("app_knock_urls")),
      });
    }
    case "app_config": {
      const next = sanitizeCfg(body.cfg, cfg);
      next.at = now;
      const noV = d => { const { v, ...r } = d || {}; return JSON.stringify(r); };
      if (noV(next.dev) !== noV(cfg.dev)) next.dev.v = now;   // a changed device setting gets a new version
      await st.put("app_cfg", next);
      await st.put("rev", ((await st.get("rev")) || 0) + 1);
      return json({ ok: true, cfg: next, computed: await dev.compute(st, now) });
    }
    case "app_status": {
      if (body.status === "clear") await st.delete("manual");
      else {
        if (!STATUSES.includes(body.status)) return json({ error: "status must be busy, away, available or ooo" }, 400);
        const mins = Math.min(20160, Math.max(5, parseInt(body.minutes, 10) || cfg.holdMinutes));   // up to 2 weeks (vacation)
        await st.put("manual", { status: body.status, src: "Web app", note: String(body.note || "").replace(/[\u0000-\u001f]/g, "").slice(0, 40), until: now + mins * 60, at: now });
      }
      await st.put("rev", ((await st.get("rev")) || 0) + 1);
      return json({ ok: true, computed: await dev.compute(st, now) });
    }
    case "app_knockaddr": {   // {dest, url}: save or (empty url) remove a knock address. Stored here only.
      const k = String(body.dest || "");
      if (!(k in KNOCK_SECRET)) return json({ error: "unknown destination" }, 400);
      const urls = (await st.get("app_knock_urls")) || {};
      const raw = String(body.url || "").trim();
      if (!raw) { delete urls[k]; await st.put("app_knock_urls", urls); return json({ ok: true, knockSet: await knockSet(dev.env, st) }); }
      let uu; try { uu = new URL(raw); } catch { return json({ error: "That isn't a web address" }, 400); }
      if (uu.protocol !== "https:" || uu.username || uu.password || uu.port) return json({ error: "Use a plain https address" }, 400);
      if (KNOCK_HOSTS[k] && !KNOCK_HOSTS[k].test(uu.hostname)) return json({ error: k === "slack" ? "A Slack incoming webhook starts with https://hooks.slack.com/" : "That doesn't look like a Teams Workflows address (it should come from Workflows or Power Automate)" }, 400);
      if (raw.length > 1500) return json({ error: "Address is too long" }, 400);
      urls[k] = raw; await st.put("app_knock_urls", urls);
      return json({ ok: true, knockSet: await knockSet(dev.env, st) });
    }
    case "app_update": {     // install the published firmware on the board
      const fw = await st.get("fw");
      if (!fw) return json({ error: "No firmware has been published yet" }, 400);
      await st.put("fw_go", { v: fw.v, at: now });
      return json({ ok: true, v: fw.v });
    }
    case "app_fx": {      // play a light show on the board now
      const name = String(body.name || "all");
      if (!/^[a-z0-9]{2,16}$/.test(name)) return json({ error: "unknown show" }, 400);
      await st.put("cmd_fx", { name, id: now });
      return json({ ok: true });
    }
    case "app_restart": {
      await st.put("cmd_reboot", { id: now, at: now });
      return json({ ok: true });
    }
    case "app_knocktest": {
      const r = await forwardKnock(dev.env, st, now, true);
      const bad = r.failed.length ? r.failed.join("; ") : r.why || "";
      return json({ ok: r.sent.length > 0 && !r.failed.length, sent: r.sent, error: bad || undefined }, r.sent.length && !r.failed.length ? 200 : 502);
    }
    case "app_notify": {
      const notes = (await st.get("notes")) || [];
      const seq = ((await st.get("noteSeq")) || 0) + 1;
      await st.put("noteSeq", seq);
      notes.unshift({ id: seq, src: "Web app", from: String(body.from || "Test").slice(0, 24), text: String(body.text || "Test notification").slice(0, 80), at: now });
      await st.put("notes", notes.slice(0, 10));
      await st.put("rev", ((await st.get("rev")) || 0) + 1);
      return json({ ok: true });
    }
    case "app_rotate": {
      const which = body.which === "device" ? "device" : body.which === "ingest" ? "ingest" : null;
      if (!which) return json({ error: "which must be ingest or device" }, 400);
      const fresh = randKey(which === "device" ? "zdv_" : "zin_");
      const k2 = { ...keys, [which]: await sha256hex(fresh), [which + "At"]: now };
      await st.put("keys", k2);
      return json({ ok: true, which, key: fresh });
    }
  }
  return json({ error: "not found" }, 404);
}

// ------------------------------------------------------------------ public routes
let UI_ETAG = "";
export async function handleApp(req, env, url, p) {
  if (p === "/app" || p === "/app/index.html") {
    if (req.method !== "GET" && req.method !== "HEAD") return json({ error: "use GET" }, 405);
    // The page only changes on deploy: a content hash lets the browser revalidate with a 304 instead of re-downloading it.
    UI_ETAG = UI_ETAG || '"' + (await sha256hex(UI_HTML)).slice(0, 20) + '"';
    const headers = {
      "content-type": "text/html; charset=utf-8", ...SEC_HEADERS, "cache-control": "no-cache", etag: UI_ETAG,
      "content-security-policy": "default-src 'none'; script-src 'self' 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; connect-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors 'none'",
    };
    if ((req.headers.get("if-none-match") || "").includes(UI_ETAG)) return new Response(null, { status: 304, headers });
    return new Response(req.method === "HEAD" ? null : UI_HTML, { headers });
  }
  if (!p.startsWith("/v1/app/")) return json({ error: "not found" }, 404);
  if (!env.APP_PASSWORD) return json({ error: "The app has no password yet. Set it with: npx wrangler secret put APP_PASSWORD" }, 503);
  if (req.method === "POST" && req.headers.get("x-zirwos-app") !== "1") return json({ error: "missing app header" }, 403);

  const authStub = env.DEVICE.get(env.DEVICE.idFromName("_app-auth"));
  const ip = req.headers.get("cf-connecting-ip") || "local";
  const authOp = async b => (await authStub.fetch(new Request("https://do/app_auth", { method: "POST", body: JSON.stringify({ ip, ...b }) }))).json();

  if (p === "/v1/app/login" && req.method === "POST") {
    const lock = await authOp({ check: true });
    if (lock.locked) return json({ error: `Too many wrong passwords. Try again in ${Math.ceil(lock.wait / 60)} min.` }, 429);
    let pw = "";
    try { pw = String((await req.json()).password || ""); } catch {}
    const ok = pw.length > 0 && safeEq(await sha256hex(pw), await sha256hex(env.APP_PASSWORD));
    if (!ok) { await authOp({}); return json({ error: "Wrong password" }, 401); }
    await authOp({ ok: true });
    return json({ ok: true }, 200, { "set-cookie": cookie(await makeSession(env), SESSION_S) });
  }
  if (p === "/v1/app/logout" && req.method === "POST") return json({ ok: true }, 200, { "set-cookie": cookie("", 0) });

  if (!(await checkSession(req, env))) return json({ error: "signed out" }, 401);
  if (p === "/v1/app/me") return json({ ok: true, device: env.APP_DEVICE || "indicate-01" });

  const m = p.match(/^\/v1\/app\/d\/([a-z0-9-]{3,40})\/(overview|config|status|notify|rotate|knocktest|knockaddr|update|restart|fx)$/i);
  if (!m) return json({ error: "not found" }, 404);
  const [, id, op] = m;
  if (op === "overview" ? req.method !== "GET" : req.method !== "POST") return json({ error: "wrong method" }, 405);
  const stub = env.DEVICE.get(env.DEVICE.idFromName(id.toLowerCase()));
  return stub.fetch(new Request(`https://do/app_${op}`, { method: req.method, body: req.method === "POST" ? await req.text() : undefined }));
}
