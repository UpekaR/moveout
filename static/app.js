/* MoveOut page logic.
   - Every security decision (service, category, score, level, rank, days, progress, recommendation) comes from
     the C++ engine through the server. This script parses local files, masks them, posts them and renders.
   - All API values are rendered as text (textContent / text nodes); no HTML-string APIs are used.
   - The session token lives only in a JavaScript variable. localStorage holds only migration statuses and
     toggles, under a salted SHA-256 key of the identifier, plus the random salt itself. */
'use strict';
(() => {
const $ = (s) => document.querySelector(s);

/* ---------- tiny DOM builder: text only ---------- */
function h(tag, props, ...kids) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(props || {})) {
    if (v === null || v === undefined || v === false) continue;
    if (k === 'class') el.className = v;
    else if (k === 'text') el.textContent = v;
    else if (k === 'style') Object.assign(el.style, v);
    else if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else el.setAttribute(k, v === true ? '' : String(v));
  }
  for (const c of kids.flat()) {
    if (c === null || c === undefined || c === false) continue;
    el.append(c instanceof Node ? c : document.createTextNode(String(c)));
  }
  return el;
}
const setText = (sel, t) => { $(sel).textContent = t; };

/* ---------- constants (display only) ---------- */
const LEVELS = ['critical', 'high', 'medium', 'low'];
const LEVEL_LABEL = { critical: 'Critical', high: 'High', medium: 'Medium', low: 'Low' };
const STATUSES = [['pending', 'Pending'], ['in_progress', 'In progress'], ['migrated', 'Migrated'],
  ['closed', 'Account closed'], ['unrelated', 'Unrelated'], ['needs_check', 'Needs manual check']];
const STATUS_IDS = STATUSES.map((s) => s[0]);
const CONFIDENCE = {
  potential: ['Possible account', 'Emails or texts suggest an account here.'],
  breach_history: ['Seen in a data breach', 'This address appeared in a breach of this service.'],
  confirmed_active: ['You confirmed you use it', 'You marked this account as yours.'],
  confirmed_dependency: ['You confirmed it relies on this address', 'You marked this address as used for login or recovery.'],
};
// Verification hint under the email field, chosen from /api/config -> verification (Phase 4 wording).
const VER_HINT = {
  simulated: 'Development mode: no email is sent. The 6-digit code is printed in the server terminal on this computer. This simulates verification and does not prove that you own the address.',
  email_otp: 'We email a 6-digit code to this address. Entering it shows that you can read its inbox. Results appear only in this browser session.',
};
const SCENARIOS = {
  email: [['closing_email', 'Closing this email address'], ['graduation', 'Graduating (university address)'],
    ['leaving_job', 'Leaving a job (work address)'], ['moving_country', 'Moving country']],
  phone: [['phone_change', 'Changing my number'], ['moving_country', 'Moving country']],
};
const FACTOR_LABEL = { recovery_dependency: 'Recovery dependency', sensitivity: 'Sensitivity',
  financial_impact: 'Financial impact', breach_exposure: 'Breach exposure', recency: 'Recency', uncertainty: 'Uncertainty' };
const PROVIDER_HELP = {
  gmail: 'Gmail: Google Account → Security → 2-Step Verification → App passwords.',
  icloud: 'iCloud: account.apple.com → Sign-In and Security → App-Specific Passwords.',
  yahoo: 'Yahoo: Account security → Generate app password.',
  outlook: 'Outlook, Hotmail and Live: Microsoft may no longer allow app passwords for IMAP on personal accounts, so scanning may fail.',
  inboxlv: 'inbox.lv: enable IMAP in the mailbox settings and use an app password if one is offered.',
  other: 'This provider is not supported for inbox scans yet. You can still import an .mbox export below.',
};

/* ---------- state ---------- */
let mode = 'email';
let token = '';          // session token: memory only
let verified = '';
let verification = '';
let analysis = null, aid = '', asecret = '', akind = '';
let storageKey = null;   // localStorage key for this identifier, or null when progress is not saved
let planInfo = null;
let breachState = 'Not run';
let mailboxUsed = false;
let filter = 'all', query = '';
let serverVerification = '';  // from /api/config
let demoMode = false, demoDataset = 'email', demoBreachState = 'Not run';
const expanded = new Set();
let busyCount = 0;

/* ---------- formatting (no date arithmetic) ---------- */
const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
const fmtDate = (iso, withYear) => {
  const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(iso || '');
  if (!m) return 'undated';
  return (+m[3]) + ' ' + MONTHS[+m[2] - 1] + (withYear ? ' ' + m[1] : '');
};
const plural = (n, one, many) => n + ' ' + (n === 1 ? one : many);
const word = () => (mode === 'phone' ? 'number' : 'address');

/* ---------- safe links: plain https only ---------- */
function safeHref(url) {
  try {
    const u = new URL(String(url || ''));
    if (u.protocol !== 'https:' || !u.hostname || u.username || u.password) return null;
    return u.href;
  } catch (e) { return null; }
}

/* ---------- Web Crypto: tokens and storage keys ---------- */
const enc = new TextEncoder();
function requireCrypto() {
  if (!(window.crypto && crypto.subtle && crypto.getRandomValues)) {
    throw new Error('This browser cannot hash data locally (Web Crypto is unavailable). Open the page at http://localhost:8000 and try again.');
  }
}
const hex = (bytes) => Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('');
let memorySalt = null;
function salt() {
  requireCrypto();
  try {
    let s = localStorage.getItem('moveout:v2:salt');
    if (!s || !/^[0-9a-f]{32}$/.test(s)) { s = hex(crypto.getRandomValues(new Uint8Array(16))); localStorage.setItem('moveout:v2:salt', s); }
    return s;
  } catch (e) {  // storage blocked: a per-page salt still keeps tokens unlinkable
    if (!memorySalt) memorySalt = hex(crypto.getRandomValues(new Uint8Array(16)));
    return memorySalt;
  }
}
async function sha256(text) { return new Uint8Array(await crypto.subtle.digest('SHA-256', enc.encode(text))); }
async function letters(value) {  // salted SHA-256 -> 8 letters (no digits reach the server)
  const d = await sha256(salt() + '|token|' + value);
  return Array.from(d.slice(0, 8), (b) => String.fromCharCode(97 + (b % 26))).join('');
}
function normalisedIdentifier(type, value) {
  const v = String(value || '').trim();
  if (type === 'email') return v.toLowerCase();
  const digits = v.replace(/\D/g, '');
  return digits.length >= 6 ? digits : '';
}
async function keyFor(type, value) {
  const n = normalisedIdentifier(type, value);
  if (!n) return null;
  return 'moveout:v2:' + hex(await sha256(salt() + '|' + type + '|' + n));  // salted, identifier-type-specific
}
const demoKey = (dataset) => 'moveout:demo:' + (dataset === 'phone' ? 'phone' : 'email');  // separate from moveout:v2:

function loadStates(key) {
  if (!key) return {};
  try {
    const raw = JSON.parse(localStorage.getItem(key) || '{}');
    const out = {};
    for (const [id, st] of Object.entries(raw || {})) {
      if (typeof id !== 'string' || id.length < 1 || id.length > 100 || !st || !STATUS_IDS.includes(st.status)) continue;
      out[id] = { status: st.status, confirmed_active: st.confirmed_active === true, confirmed_dependency: st.confirmed_dependency === true };
    }
    return out;
  } catch (e) { return {}; }
}
function saveStates(key, states) {
  if (!key) return;
  try { localStorage.setItem(key, JSON.stringify(states)); } catch (e) { /* storage blocked: progress lives for this page only */ }
}
function currentStates() {
  const s = {};
  for (const a of (analysis ? analysis.accounts : [])) {
    s[a.id] = { status: a.status, confirmed_active: a.confirmed_active, confirmed_dependency: a.confirmed_dependency };
  }
  return s;
}

/* ---------- has_code: same rules as backend/sanitize.py, before masking ---------- */
const CONVERSATION = /^\s*(re|fw|fwd|aw|sv|vs|wg|tr|ats)\s*(\[\d+\])?\s*:/i;  // replies/forwards carry no code signal
const NW = '[^\\p{L}\\p{N}_]';
const CAND = new RegExp('(?<![\\p{L}\\p{N}_])(\\d{3}[- ]\\d{3}|\\d{4,8})(?![\\p{L}\\p{N}_])', 'gu');
const SMSKW = new RegExp('(?:^|' + NW + ')(code|kods|kodu|код|verif|otp|pin|parol|password|log ?in|sign ?in|apstiprin)', 'iu');
const EXPL = new RegExp('(?:^|' + NW + ')(code|kods|kodu|код|otp|pin|passcode)(?![\\p{L}\\p{N}_])', 'iu');
const MAILKW = /(\bcode\b|verification code|one-time|\botp\b|password|\breset|security code|sign-in code|sign in code)/i;
const isYear = (c) => c.length === 4 && +c >= 1900 && +c <= 2099;  // a bare year such as 2026 is not a code
const cands = (t) => { const all = [...String(t || '').matchAll(CAND)].map((m) => m[1]); return [all.filter((c) => !isYear(c)), all.filter(isYear)]; };
const hasCodeSms = (t) => { if (!SMSKW.test(t || '')) return false; const [c, y] = cands(t); return c.length > 0 || (y.length > 0 && EXPL.test(t)); };
const hasCodeEmail = (s) => MAILKW.test(s || '') || cands(s)[0].length > 0;

/* ---------- masking before upload (the server sanitises everything again) ---------- */
const EMAIL = /[\w.+'%-]+@[\w-]+(?:\.[\w-]+)+/g;
const maskText = (t) => String(t || '').replace(EMAIL, '[address]').replace(/\d/g, '•').replace(/\s+/g, ' ').trim().slice(0, 300);
function ownNumber(raw) {
  const a = String(raw).replace(/\D/g, ''), b = normalisedIdentifier('phone', $('#ident').value);
  return a.length >= 6 && !!b && (a === b || a.endsWith(b.slice(-8)) || b.endsWith(a.slice(-8)));
}
async function smsSender(raw) {
  const s = String(raw || '').trim();
  if (/^[\d+\s\-().]+$/.test(s) && /\d/.test(s)) {
    if (ownNumber(s)) return null;  // your own number
    return 'number-' + await letters(s.replace(/\D/g, ''));
  }
  return s.replace(EMAIL, '[address]').replace(/\d/g, '•').slice(0, 64) || 'Unknown sender';
}
async function emailSender(from) {
  const m = String(from || '').match(/^\s*"?([^"<]*?)"?\s*<([^>]+)>/);
  const addr = (m ? m[2] : (String(from).match(EMAIL) || [''])[0]).trim();
  const name = (m ? m[1] : '').replace(/[<>"]/g, '').replace(EMAIL, '').replace(/\d/g, '•').trim().slice(0, 64);
  if (!addr.includes('@')) return name || null;
  const me = normalisedIdentifier('email', mode === 'email' ? (verified || $('#em').value) : '');
  if (me && addr.toLowerCase() === me) return null;  // mail you sent yourself is not a service
  const domain = addr.split('@').pop().replace(/\d/g, '•');
  return (name ? '"' + name + '" ' : '') + '<h' + await letters(addr.toLowerCase()) + '@' + domain + '>';
}
function decodeMime(s) {
  return s.replace(/=\?([\w-]+)\?([BQ])\?([^?]*)\?=/gi, (_, cs, encd, txt) => {
    try {
      const bytes = encd.toUpperCase() === 'B'
        ? Uint8Array.from(atob(txt), (c) => c.charCodeAt(0))
        : Uint8Array.from(txt.replace(/_/g, ' ').replace(/=([0-9A-F]{2})/gi, (x, hx) => String.fromCharCode(parseInt(hx, 16))), (c) => c.charCodeAt(0));
      return new TextDecoder(cs).decode(bytes);
    } catch (e) { return txt; }
  });
}
const isoLocal = (d) => d.getFullYear() + '-' + String(d.getMonth() + 1).padStart(2, '0') + '-' + String(d.getDate()).padStart(2, '0');
async function smsItem(from, body, when) {
  const sender = await smsSender(from);
  if (sender === null) return null;
  return { source: 'sms', sender, text: maskText(body), date: when ? isoLocal(when) : null, has_code: hasCodeSms(body) };
}
async function parseSmsXml(text) {
  const d = new DOMParser().parseFromString(text, 'text/xml');
  const out = [];
  for (const el of d.getElementsByTagName('sms')) {
    const t = +el.getAttribute('date');
    out.push(await smsItem(el.getAttribute('address') || '', el.getAttribute('body') || '', isFinite(t) && t > 0 ? new Date(t) : null));
  }
  return out;
}
async function parseMbox(text) {
  const parts = text.split(/\r?\n(?=From [^\r\n]*\r?\n)/), out = [];
  for (const p of parts) {
    const head = p.slice(0, 8000).split(/\r?\n\r?\n/)[0].replace(/\r?\n[ \t]+/g, ' ');
    const get = (hn) => (head.match(new RegExp('^' + hn + ':[ \\t]*(.*)$', 'mi')) || [])[1] || '';
    const from = decodeMime(get('From'));
    if (!from) continue;
    const subject = decodeMime(get('Subject')), dt = new Date(get('Date'));
    const sender = await emailSender(from);
    out.push(sender === null ? null : { source: 'email', sender, text: maskText(subject), date: isNaN(dt) ? null : isoLocal(dt), has_code: hasCodeEmail(subject) && !CONVERSATION.test(subject) });
  }
  return out;
}

/* ---------- server ---------- */
const say = (t, kind) => { const s = $('#status'); s.textContent = t; s.classList.toggle('err', kind === 'err'); s.classList.toggle('busy', kind === 'busy'); };
// The session token goes only to endpoints that need it: never to demo endpoints, and never with an
// import or demo analysis (those open with their owner secret).
function wantsToken(path) {
  if (!token || path.startsWith('/api/demo/')) return false;
  if (path.startsWith('/api/analysis/')) return akind === 'live';
  return true;
}
async function api(path, body, method, extraHeaders) {
  const headers = Object.assign({ 'Content-Type': 'application/json' }, wantsToken(path) ? { Authorization: 'Bearer ' + token } : {}, extraHeaders || {});
  let r;
  try { r = await fetch(path, { method: method || (body ? 'POST' : 'GET'), headers, body: body ? JSON.stringify(body) : undefined }); }
  catch (e) { throw new Error('The MoveOut server is not reachable. Start it with: uvicorn backend.server:app'); }
  let j = {};
  try { j = await r.json(); } catch (e) { /* empty body */ }
  if (r.status === 401 && token) { token = ''; verified = ''; verification = ''; renderVerification(); }
  if (!r.ok) throw new Error(typeof j.detail === 'string' ? j.detail : 'Server error ' + r.status);
  return j;
}
function setBusy(on) {
  busyCount += on ? 1 : -1;
  const b = busyCount > 0;
  for (const el of document.querySelectorAll('button, select, input[type=file]')) {
    if (b) { if (!el.disabled) { el.dataset.busyLock = '1'; el.disabled = true; } }
    else if (el.dataset.busyLock) { delete el.dataset.busyLock; el.disabled = false; }
  }
}
async function run(label, fn) {
  setBusy(true);
  if (label) say(label, 'busy');
  try { await fn(); } catch (e) { say(e.message || 'Something went wrong.', 'err'); } finally { setBusy(false); }
}
const ownerHeaders = () => (asecret ? { 'X-Analysis-Secret': asecret } : {});

/* ---------- analysis context ---------- */
function clearContext(reason) {
  analysis = null; aid = ''; asecret = ''; akind = ''; storageKey = null;
  mailboxUsed = false; breachState = 'Not run'; demoBreachState = 'Not run'; expanded.clear(); filter = 'all';
  if (reason) say(reason);
  render();
}
async function applyAnalysis(resp, kind, secret) {
  analysis = resp.analysis; aid = resp.analysis_id; akind = kind; if (secret !== undefined) asecret = secret || '';
  analysis.dropped_self_sent = resp.dropped_self_sent;
  if (kind === 'demo') storageKey = demoKey(demoDataset);
  else if (kind === 'live') storageKey = await keyFor('email', verified);
  else storageKey = await keyFor(mode, mode === 'email' ? $('#em').value : $('#ident').value);
  // Restore saved progress for this identifier: send the complete map (PUT replaces it).
  const saved = loadStates(storageKey);
  const cur = currentStates();
  const merged = Object.assign({}, cur, saved);
  const differs = Object.keys(saved).some((id) => cur[id] && JSON.stringify(cur[id]) !== JSON.stringify(saved[id]));
  if (differs) {
    const j = await api('/api/analysis/' + encodeURIComponent(aid) + '/states', { user_states: merged }, 'PUT', ownerHeaders());
    analysis = j.analysis; analysis.dropped_self_sent = j.dropped_self_sent;
  }
  saveStates(storageKey, Object.assign(saved, currentStates()));
  render();
}
async function updateStates(states) {
  const j = await api('/api/analysis/' + encodeURIComponent(aid) + '/states', { user_states: states }, 'PUT', ownerHeaders());
  analysis = j.analysis; analysis.dropped_self_sent = j.dropped_self_sent;
  saveStates(storageKey, Object.assign(loadStates(storageKey), currentStates()));
  render();
}

/* ---------- countdown: engine numbers only, debounced ---------- */
let planTimer = 0;
function schedulePlan() { clearTimeout(planTimer); planTimer = setTimeout(refreshPlan, 300); }
async function refreshPlan() {
  const body = { scenario: $('#scenario').value, deadline: $('#when').value || null };
  try {
    if (analysis && aid) {
      const j = await api('/api/analysis/' + encodeURIComponent(aid) + '/settings', body, 'PUT', ownerHeaders());
      analysis = j.analysis; analysis.dropped_self_sent = j.dropped_self_sent;
    } else {
      planInfo = await api('/api/plan', Object.assign({ identifier_type: mode }, body));
    }
    render();
  } catch (e) { say(e.message, 'err'); }
}

/* ---------- setup controls ---------- */
function fillScenarios() {
  const sel = $('#scenario');
  sel.replaceChildren(...SCENARIOS[mode].map(([v, l]) => h('option', { value: v, text: l })));
  sel.value = SCENARIOS[mode][0][0];
}
function setMode(m) {
  if (demoMode) { startDemo(m); return; }  // in demo mode the type buttons switch the dataset
  if (m === mode) return;
  applyMode(m);
  clearContext(analysis ? 'Identifier type changed: the previous results were cleared so evidence and progress never mix.' : '');
  schedulePlan();
}
function applyMode(m) {
  if (m === mode) return;
  mode = m;
  $('#mEmail').setAttribute('aria-pressed', String(m === 'email'));
  $('#mPhone').setAttribute('aria-pressed', String(m === 'phone'));
  $('#emailIdent').hidden = m !== 'email'; $('#phoneIdent').hidden = m !== 'phone';
  $('#emailFlow').hidden = m !== 'email'; $('#phoneFlow').hidden = m !== 'phone';
  fillScenarios();
  planInfo = null;
}
function identifierChanged() {
  if (analysis && akind !== 'live') clearContext('Identifier changed: the previous results were cleared so evidence and progress never mix.');
}

/* ---------- rendering ---------- */
function renderVerification() {
  const b = $('#verBadge');
  b.hidden = !verification;
  b.classList.toggle('sim', verification === 'simulated');
  b.textContent = verification === 'simulated' ? 'Simulated verification — ownership not proven (development mode)'
    : verification === 'email_otp' ? 'Inbox access verified (email code)' : '';
  if (demoMode) b.hidden = true;
  setText('#verHint', VER_HINT[serverVerification] || '');
  $('#s3').hidden = !token;
  $('#em').disabled = !!token; $('#send').disabled = !!token;
  const domain = (verified.split('@')[1] || '').toLowerCase();
  const prov = { 'gmail.com': 'gmail', 'googlemail.com': 'gmail', 'icloud.com': 'icloud', 'me.com': 'icloud', 'mac.com': 'icloud',
    'yahoo.com': 'yahoo', 'outlook.com': 'outlook', 'hotmail.com': 'outlook', 'live.com': 'outlook', 'msn.com': 'outlook', 'inbox.lv': 'inboxlv' }[domain] || 'other';
  setText('#provHelp', token ? PROVIDER_HELP[prov] : '');
}
function renderCountdown() {
  const days = analysis ? analysis.summary.days_remaining : planInfo ? planInfo.days_remaining : null;
  const b = $('#days'), p = $('#countP');
  if (days === null || days === undefined) { b.textContent = '—'; p.textContent = 'Pick the date the old one stops working.'; return; }
  if (days < 0) { b.textContent = '0'; p.textContent = 'Deadline passed ' + plural(-days, 'day', 'days') + ' ago.'; return; }
  b.textContent = String(days);
  p.textContent = days === 0 ? 'The old ' + word() + ' stops working today.' : 'until the old ' + word() + ' stops working.';
}
function card(value, label, cls) { return h('div', { class: 'card ' + (cls || '') }, h('b', { text: value }), h('span', { text: label })); }
function evidenceChips(acc) {
  return acc.evidence.map((e) => {
    if (e.source === 'breach') return h('span', { class: 'ev', text: 'Breach ' + String(e.last || '').slice(0, 4) });
    const src = e.source === 'sms' ? (e.has_code ? 'SMS code' : 'SMS') : (e.has_code ? 'Email code' : 'Email');
    return h('span', { class: 'ev', text: src + ' ×' + e.count + ' · last ' + fmtDate(e.last, false) });
  });
}
function accountCard(acc) {
  const conf = CONFIDENCE[acc.confidence] || [acc.confidence, ''];
  const confText = (conf[0] + '').replace(/this address$/, 'this ' + word());  // 'number' for phones, as in reports
  const open = expanded.has(acc.id);
  const detailId = 'd-' + acc.id.replace(/[^a-z0-9]/gi, '-');
  const select = h('select', { 'aria-label': 'Status of ' + acc.name, onchange: (ev) => {
    const states = currentStates(); states[acc.id].status = ev.target.value;
    run('Updating…', () => updateStates(states).then(() => say('Status saved. Scores do not change with status.')));
  } }, STATUSES.map(([v, l]) => h('option', { value: v, text: l, selected: acc.status === v })));
  const top = h('div', { class: 'top' },
    h('div', {},
      h('h4', {}, h('span', { class: 'nm', text: acc.name }),
        h('span', { class: 'lvl c-' + acc.level, text: LEVEL_LABEL[acc.level] + ' · ' + acc.score + '/100' }),
        h('span', { class: 'conf', title: conf[1], text: confText + ' · ' + acc.confidence_strength + ' evidence' })),
      h('div', { class: 'evs' }, evidenceChips(acc))),
    h('div', { class: 'acts' }, select,
      h('button', { class: 'more', type: 'button', 'aria-expanded': String(open), 'aria-controls': detailId,
        onclick: () => { open ? expanded.delete(acc.id) : expanded.add(acc.id); renderList(); }, text: open ? 'Hide details' : 'Details' })));
  const kids = [top];
  if (open) {
    const href = safeHref(acc.url);
    const toggle = (field, label) => h('label', { class: 'tog' },
      h('input', { type: 'checkbox', checked: acc[field], onchange: (ev) => {
        const states = currentStates(); states[acc.id][field] = ev.target.checked;
        run('Updating…', () => updateStates(states).then(() => say('Saved.')));
      } }), label);
    kids.push(h('div', { class: 'detail', id: detailId },
      acc.factors.map((f) => h('div', { class: 'fac' },
        h('span', { text: FACTOR_LABEL[f.name] || f.name }),
        h('div', { class: 'bar', title: f.points + ' of ' + f.weight + ' points' }, h('span', { style: { width: (f.weight ? Math.min(100, f.points / f.weight * 100) : 0) + '%' } })),
        h('output', { text: f.points + ' / ' + f.weight }),
        h('span', { class: 'ex', text: f.explanation }))),
      h('p', {}, h('b', { text: 'Next: ' }), acc.recommendation),
      acc.how ? h('p', {}, h('b', { text: 'How: ' }), acc.how, acc.how_is_generic ? h('span', { class: 'generic', text: 'General guidance' }) : null) : null,
      href ? h('p', {}, h('a', { class: 'go', href, target: '_blank', rel: 'noopener noreferrer', text: 'Open site ↗' })) : null,
      toggle('confirmed_active', 'I use this account'),
      toggle('confirmed_dependency', 'It uses this ' + word() + ' for login or recovery')));
  }
  return h('div', { class: 'acc' + (acc.resolved ? ' done' : '') }, kids);
}
function renderList() {
  const list = analysis ? analysis.accounts : [];
  const qq = query.trim().toLowerCase();
  const match = (a) => (filter === 'all' || (filter === 'unresolved' && !a.resolved) || (filter === 'resolved' && a.resolved) || a.level === filter)
    && (!qq || a.name.toLowerCase().includes(qq) || a.category.toLowerCase().includes(qq));
  // Engine order (priority_rank) is kept; the page never re-sorts.
  const needs = list.filter((a) => !a.resolved && match(a));
  const done = list.filter((a) => a.resolved && match(a));
  $('#needs').replaceChildren(...needs.map(accountCard));
  $('#resolved').replaceChildren(...done.map(accountCard));
  $('#needsH').hidden = !needs.length; $('#resolvedH').hidden = !done.length;
  const e = $('#empty');
  e.hidden = !!(needs.length || done.length);
  e.textContent = !list.length ? (analysis ? 'No potential accounts were found in these messages. Discovery may be incomplete.'
    : 'No accounts yet. Choose what you are leaving, then scan or try the sample data.') : 'No accounts match this filter.';
  const s = analysis && analysis.summary;
  const chipDefs = [['all', 'All', list.length], ...LEVELS.map((l) => [l, LEVEL_LABEL[l], s ? s.by_level[l] : 0]),
    ['unresolved', 'Unresolved', list.filter((a) => !a.resolved).length], ['resolved', 'Resolved', s ? s.resolved : 0]];
  $('#chips').replaceChildren(...chipDefs.map(([k, l, n]) => h('button', { class: 'chip', type: 'button', 'aria-pressed': String(filter === k),
    onclick: () => { filter = k; renderList(); }, text: l + ' ' + n })));
}
function render() {
  setHints();
  renderVerification();
  renderCountdown();
  const a = analysis, s = a && a.summary;
  $('#synthBanner').hidden = !(a && a.synthetic) || demoMode;
  $('#demoBanner').hidden = !demoMode; $('#demoBadge').hidden = !demoMode; $('#demoFlow').hidden = !demoMode;
  $('#emailFlow').hidden = demoMode || mode !== 'email'; $('#phoneFlow').hidden = demoMode || mode !== 'phone';
  $('#drop').hidden = demoMode; $('#demoIdent').hidden = !demoMode;
  $('#emailIdent').hidden = demoMode || mode !== 'email'; $('#phoneIdent').hidden = demoMode || mode !== 'phone';
  $('#demoBreach').hidden = !(demoMode && mode === 'email'); $('#demoBreachBadge').hidden = !(demoMode && mode === 'email');
  setText('#demoBreachBadge', 'Breach check: ' + demoBreachState);
  for (const id of ['#dlHtml', '#dlMd']) if (!$(id).dataset.busyLock) $(id).disabled = !(a && aid);
  $('#mailBadge').hidden = !mailboxUsed;
  setText('#breachBadge', 'Breach check: ' + breachState);
  $('#summary').hidden = !a;
  if (a) {
    setText('#totalLine', plural(s.total, 'potential account', 'potential accounts') + ' found — based on the messages scanned; some accounts may be missing.');
    const cards = [card(s.total, 'Potential accounts'), card(s.unresolved_critical, 'Critical unresolved', 'crit'),
      card(s.unresolved_high, 'High unresolved', 'high'), card(s.progress_pct + '%', 'Progress')];
    if (s.days_remaining !== null && s.days_remaining !== undefined) cards.push(card(s.days_remaining < 0 ? 'Passed' : s.days_remaining, 'Days left'));
    if (s.pace_per_week !== null && s.pace_per_week !== undefined) cards.push(card(s.pace_per_week, 'Pace per week'));
    $('#cards').replaceChildren(...cards);
    const total = Math.max(1, s.total);
    $('#dist').replaceChildren(...LEVELS.filter((l) => s.by_level[l]).map((l) => h('span', { class: 'bg-' + l, title: LEVEL_LABEL[l] + ' ' + s.by_level[l], style: { width: (s.by_level[l] / total * 100) + '%' } })));
    $('#dist').setAttribute('aria-label', 'Risk distribution: ' + LEVELS.map((l) => LEVEL_LABEL[l] + ' ' + s.by_level[l]).join(', '));
    $('#legend').replaceChildren(...LEVELS.map((l) => h('span', {}, h('i', { class: 'bg-' + l }), LEVEL_LABEL[l] + ' ' + s.by_level[l])));
    setText('#next', a.next_action);
    setText('#disc', a.disclaimer);
    setText('#counts', s.ignored_personal + ' personal emails and ' + s.ignored_unmatched + ' unrelated senders were not counted as accounts · '
      + plural(s.merged_duplicates, 'duplicate sender was', 'duplicate senders were') + ' merged into existing accounts'
      + (a.dropped_self_sent !== null && a.dropped_self_sent !== undefined ? ' · ' + plural(a.dropped_self_sent, 'email you sent yourself was', 'emails you sent yourself were') + ' skipped' : '') + '.');
  } else {
    setText('#counts', '');
  }
  setText('#persistNote', !a ? '' : (storageKey || '').startsWith('moveout:demo:') ? 'Demo progress is saved separately from real data.'
    : storageKey ? 'Your statuses are saved in this browser for this identifier only.'
      : 'Progress for this import is not saved: enter the ' + word() + ' above to keep it in this browser.');
  $('#forget').hidden = !storageKey;
  renderList();
}

/* ---------- actions ---------- */
async function analyseItems(items, label) {
  const dropped = items.filter((x) => x === null).length;
  let ev = items.filter(Boolean);
  if (ev.length > 20000) ev = ev.slice(-20000);
  if (!ev.length) throw new Error('No usable messages found' + (label ? ' in ' + label : '') + '.');
  const ident = mode === 'email' ? (verified || $('#em').value.trim()) : $('#ident').value.trim();
  const j = await api('/api/analyze', { identifier_type: mode, identifier: ident || null, scenario: $('#scenario').value,
    deadline: $('#when').value || null, synthetic: false, evidence: ev });
  await applyAnalysis(j, 'import', j.owner_secret);
  return { sent: ev.length, dropped };
}
async function scanFile(file) {
  await run('Reading ' + file.name + '…', async () => {
    requireCrypto();
    const text = await file.text();
    const isXml = /<smses|<sms\s/i.test(text.slice(0, 4000));
    if (isXml && mode !== 'phone') setMode('phone');
    if (!isXml && mode !== 'email') setMode('email');
    say('Masking ' + file.name + ' in this tab…', 'busy');
    const items = isXml ? await parseSmsXml(text) : await parseMbox(text);
    say('Analysing ' + items.length.toLocaleString() + ' masked messages…', 'busy');
    const r = await analyseItems(items, file.name);
    say('Analysed ' + r.sent.toLocaleString() + ' masked messages' + (r.dropped ? ' (' + r.dropped + ' sent by you were skipped)' : '') + '. Digits and addresses were masked before upload.');
  });
}
/* ---------- demo mode: synthetic datasets live on the server (demo/), one source of truth ---------- */
async function startDemo(dataset) {
  await run('Loading the synthetic demo…', async () => {
    const ds = dataset === 'phone' ? 'phone' : 'email';
    if (analysis) clearContext();
    demoMode = true; demoDataset = ds; $('#demoSet').value = ds;
    applyMode(ds === 'phone' ? 'phone' : 'email');
    const j = await api('/api/demo/start', { dataset: ds, scenario: $('#scenario').value, deadline: $('#when').value || null });
    await applyAnalysis(j, 'demo', j.owner_secret);
    say((ds === 'email' ? 'Demo inbox' : 'Demo SMS') + ' analysed: invented messages for an invented person. Synthetic data — not a real scan.');
  });
}
async function demoBreaches() {
  if (!demoMode || !aid) return;
  await run('Checking the synthetic breach records…', async () => {
    const j = await api('/api/demo/' + encodeURIComponent(aid) + '/breaches', null, 'POST', ownerHeaders());
    demoBreachState = j.breaches.length ? plural(j.breaches.length, 'breach', 'breaches') + ' found (synthetic)' : 'No breaches found (synthetic)';
    await applyAnalysis(j, 'demo');
    say('Synthetic breach check done: ' + plural(j.breaches.length, 'invented breach record', 'invented breach records') + ' added.');
  });
}
function exitDemo() {
  demoMode = false;
  clearContext('Demo closed. Demo progress stays saved separately; nothing from the demo is mixed with real data.');
  schedulePlan();
}

/* ---------- report download: fetch with the owner header, then a Blob; no token or secret in any URL ---------- */
async function downloadReport(fmt) {
  if (!analysis || !aid) return;
  await run('Preparing the report…', async () => {
    const path = '/api/analysis/' + encodeURIComponent(aid) + '/report?format=' + (fmt === 'html' ? 'html' : 'markdown');
    const headers = Object.assign({}, wantsToken(path) ? { Authorization: 'Bearer ' + token } : {}, ownerHeaders());
    let r;
    try { r = await fetch(path, { headers }); } catch (e) { throw new Error('The MoveOut server is not reachable.'); }
    if (!r.ok) {
      let j = {};
      try { j = await r.json(); } catch (e) { /* empty body */ }
      throw new Error(typeof j.detail === 'string' ? j.detail : 'Server error ' + r.status);
    }
    const m = /filename="([A-Za-z0-9._-]+)"/.exec(r.headers.get('Content-Disposition') || '');
    const name = m ? m[1] : 'MoveOut-report' + (fmt === 'html' ? '.html' : '.md');
    const url = URL.createObjectURL(await r.blob());
    const link = document.createElement('a');
    link.download = name;
    link.href = url;  // a local blob: URL created above, never server or user text
    document.body.append(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(url), 2000);
    say('Report downloaded: ' + name + (fmt === 'html' ? '. Open it in your browser and choose Print → Save as PDF.' : '.'));
  });
}
async function sendCode() {
  const em = $('#em').value.trim();
  if (!/^[^@\s]+@[^@\s]+\.[a-z]{2,}$/i.test(em)) { say('Enter a valid email address first.', 'err'); $('#em').focus(); return; }
  await run('Sending…', async () => {
    const j = await api('/api/start', { email: em });
    $('#s2').hidden = false; $('#code').value = ''; $('#code').focus();
    say(j.verification === 'simulated' ? 'Simulated verification: no mail server is set up, so the code was printed in the server terminal. This does not prove you own the address.'
      : 'Code sent. Check your inbox and spam folder.');
  });
}
async function verifyCode() {
  await run('Checking…', async () => {
    const em = $('#em').value.trim();
    const j = await api('/api/verify', { email: em, code: $('#code').value });
    if (analysis && akind !== 'live') clearContext();
    token = j.token; verified = j.email; verification = j.verification;
    $('#s2').hidden = true;
    render();
    say(verification === 'simulated' ? 'Simulated verification only: this does not prove you own the address.' : 'Inbox access verified. Choose how to find the places this address is used.');
  });
}
async function checkBreaches() {
  await run('Checking data breaches…', async () => {
    let j;
    try { j = await api('/api/breaches'); } catch (e) { breachState = 'Unavailable'; render(); throw e; }
    breachState = j.breaches.length ? plural(j.breaches.length, 'breach', 'breaches') + ' found' : 'No breaches found';
    await applyAnalysis(j, 'live', '');
    say(j.breaches.length ? 'This address appeared in ' + plural(j.breaches.length, 'data breach', 'data breaches') + '.' : 'Checked: no known breach for this address.');
  });
}
async function scanInbox() {
  const pw = $('#apw').value.trim();
  if (!pw) { say('Enter an app password for your mailbox first.', 'err'); $('#apw').focus(); return; }
  await run('Scanning your mailbox: reading sender, subject and date lines. This can take a minute…', async () => {
    let j;
    try { j = await api('/api/inbox', { app_password: pw, scenario: $('#scenario').value, deadline: $('#when').value || null }); }
    finally { $('#apw').value = ''; }
    mailboxUsed = true;
    if (j.breach_check === 'unavailable') breachState = 'Unavailable';
    await applyAnalysis(j, 'live', '');
    say('Scanned ' + j.scanned.toLocaleString() + ' emails; ' + j.kept.toLocaleString() + ' were analysed.');
  });
}

/* ---------- wiring (no inline handlers: CSP script-src 'self') ---------- */
$('#mEmail').addEventListener('click', () => setMode('email'));
$('#mPhone').addEventListener('click', () => setMode('phone'));
$('#scenario').addEventListener('change', schedulePlan);
$('#when').addEventListener('input', schedulePlan);
$('#em').addEventListener('change', identifierChanged);
$('#ident').addEventListener('change', identifierChanged);
$('#send').addEventListener('click', sendCode);
$('#resend').addEventListener('click', sendCode);
$('#em').addEventListener('keydown', (e) => { if (e.key === 'Enter') sendCode(); });
$('#verify').addEventListener('click', verifyCode);
$('#code').addEventListener('keydown', (e) => { if (e.key === 'Enter') verifyCode(); });
$('#breach').addEventListener('click', checkBreaches);
$('#inbox').addEventListener('click', scanInbox);
$('#demoBtn').addEventListener('click', () => startDemo($('#demoSet').value));
$('#exitDemo').addEventListener('click', exitDemo);
$('#demoBreach').addEventListener('click', demoBreaches);
$('#dlHtml').addEventListener('click', () => downloadReport('html'));
$('#dlMd').addEventListener('click', () => downloadReport('markdown'));
$('#file').addEventListener('change', (e) => { const f = e.target.files[0]; if (f) scanFile(f); e.target.value = ''; });
const drop = $('#drop');
['dragenter', 'dragover'].forEach((t) => drop.addEventListener(t, (e) => { e.preventDefault(); drop.classList.add('on'); }));
['dragleave', 'drop'].forEach((t) => drop.addEventListener(t, (e) => { e.preventDefault(); drop.classList.remove('on'); }));
drop.addEventListener('drop', (e) => { const f = e.dataTransfer.files[0]; if (f) scanFile(f); });
$('#q').addEventListener('input', (e) => { query = e.target.value; renderList(); });
$('#reset').addEventListener('click', () => { query = ''; $('#q').value = ''; clearContext('Cleared. Nothing scanned yet.'); });
$('#forget').addEventListener('click', () => {
  if (!storageKey) return;
  try { localStorage.removeItem(storageKey); } catch (e) { /* storage blocked */ }
  say('Saved progress for this identifier was removed from this browser.');
});
$('#copy').addEventListener('click', async () => {
  const list = analysis ? analysis.accounts : [];
  const btn = $('#copy');
  if (!list.length) { btn.textContent = 'Nothing to copy'; setTimeout(() => { btn.textContent = 'Copy checklist'; }, 1500); return; }
  const txt = 'MoveOut checklist (potential accounts; discovery may be incomplete)\n' + list.map((x) => (x.resolved ? '[x] ' : '[ ] ') + x.name + ' (' + LEVEL_LABEL[x.level] + ', ' + x.score + '/100) — ' + (x.how || x.recommendation)).join('\n');
  try { await navigator.clipboard.writeText(txt); btn.textContent = 'Copied'; } catch (e) { btn.textContent = 'Copy blocked'; }
  setTimeout(() => { btn.textContent = 'Copy checklist'; }, 1500);
});
function setHints() {
  setText('#whenH', mode === 'phone' ? 'Carriers may give a disconnected number to a new customer after a period that varies by country and carrier.'
    : 'Some providers and institutions delete addresses; some may later reissue them. Either way, password resets sent there stop reaching you.');
  setText('#dropP', mode === 'phone' ? 'Drop an SMS backup (.xml). Digits are masked in this tab before upload.' : 'Or drop an email export (.mbox) from Google Takeout. Digits and addresses are masked in this tab before upload.');
}
try { localStorage.removeItem('moveout-done'); } catch (e) { /* v0.1 list shared across identifiers */ }
fillScenarios();
render();
schedulePlan();
// Server mode: the verification hint and, for presentations, MOVEOUT_DEMO=1 opens the page in demo mode.
api('/api/config').then((cfg) => {
  serverVerification = cfg.verification || '';
  render();
  if (cfg.demo_default && !analysis) startDemo('email');
}).catch(() => { /* the status line already explains a missing server on the first action */ });
})();
