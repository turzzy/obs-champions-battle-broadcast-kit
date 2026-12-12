// Stream Deck plugin of the Champions Battle Broadcast Kit (対戦配信).
// 相手の選出: six keys show the opponent's six from the Team Preview, as images made by the OBS plugin, and mark the
// ones the opponent brought into the battle; one more key clears the marks.
// 大会: +1 for the left / right player (name and score on the key), undo the last +1, start the next match (long
// press) and the three game feeds.
// 個人配信: name mosaic and selection cover (on / off on the key; the cover key also shows the range set in OBS),
// highlight, counter +1, clear lists and today's
// record (win / loss / draw / undo). The keys run the same operations as the dock buttons and the hotkeys.
// Talks to OBS through obs-websocket v5: CallVendorRequest GetDeckKeys (every key's state) and DeckKeyAction (one
// key's operation, its outcome as the vendor event DeckKeyResult), and the vendor event DeckKeysChanged. No npm packages: Node 24's
// WebSocket and crypto only.
'use strict';

const crypto = require('node:crypto');

const VENDOR = 'obs-champions-battle-broadcast-kit'; // obs-websocket vendor name of the OBS plugin
const PLUGIN = 'com.champions-battle-broadcast-kit.deck';
const ACTION_SLOT = PLUGIN + '.slot';
const ACTION_CLEAR = PLUGIN + '.clear';
const ACTION_SCORE = PLUGIN + '.score'; // settings.side: left / right
const ACTION_UNDO = PLUGIN + '.undo';
const ACTION_NEXT = PLUGIN + '.next';
const ACTION_FEED = PLUGIN + '.feed'; // settings.feed: player / player2 / spectator
// 個人配信 (the same as the OBS hotkeys)
const ACTION_MASK = PLUGIN + '.namemask';
const ACTION_COVER = PLUGIN + '.cover';
const ACTION_MARKER = PLUGIN + '.marker';
const ACTION_COUNTER = PLUGIN + '.counter';
const ACTION_CLEARLISTS = PLUGIN + '.clearlists';
const ACTION_RECORD = PLUGIN + '.record'; // settings.result: win / loss / draw / undo
const OPPONENT_ACTIONS = [ACTION_SLOT, ACTION_CLEAR];
const PERSONAL_ACTIONS = [ACTION_MASK, ACTION_COVER, ACTION_MARKER, ACTION_COUNTER, ACTION_CLEARLISTS, ACTION_RECORD];
const HOLD_MS = 1000; // long press for 次の試合を開始
const KEY_SIZE = 144;
const POLL_MS = 1000;
const RETRY_MS = 3000;
const VENDOR_EVENTS = 1 << 9; // obs-websocket EventSubscription.Vendors

// ------------------------------------------------------------------------------------------------ arguments
function parseArgs(argv) {
	const out = {};
	for (let i = 2; i + 1 < argv.length; i += 2)
		out[argv[i].replace(/^-+/, '')] = argv[i + 1];
	return out;
}
const args = parseArgs(process.argv);
let info = {};
try {
	info = JSON.parse(args.info || '{}');
} catch {
	info = {};
}
const english = !String((info.application && info.application.language) || 'ja').startsWith('ja');

const T = english
	? {
			offline: 'OBS not\nconnected',
			noPlugin: 'OBS plugin\nnot found',
			auth: 'Wrong\npassword',
			clear: 'Clear\nmarks',
			marked: (n, p) => `${n}/${p} marked`,
			waiting: 'Waiting',
			left: 'Left', right: 'Right', plus: '+1',
			undo: 'Undo\nlast +1', nothingToUndo: 'Nothing\nto undo',
			next: 'Next match', hold: 'Hold to start', emptyDraft: 'Draft is\nempty', holding: 'Keep holding…',
			decided: 'Decided',
			feeds: { player: 'Left player', player2: 'Right player', spectator: 'Spectator' },
			onAir: 'On air', notSet: 'Not set', toSwitch: 'Press to switch',
			noMatch: 'No match',
			nameMask: 'Name\nmosaic', selectionCover: 'Selection\ncover', on: 'On', off: 'Off',
			scopeFixed: 'Moves only', scopeFull: 'Whole', withScope: (state, s) => `${state} · ${s}`,
			marker: 'Highlight', markerReady: 'Press to save', markerChapter: '+ recording chapter',
			markerIdle: 'While live or\nrecording', saved: 'Saved',
			counter: 'Counter',
			clearLists: 'Clear\nlists', listsCleared: 'Cleared until\nnext preview',
			win: 'Won', loss: 'Lost', draw: 'Draw', resultUndo: 'Undo last\nresult', noResultUndo: 'Nothing\nto undo',
			today: (w, l, d) => `Today ${w}-${l}` + (d > 0 ? `-${d}` : ''),
	  }
	: {
			offline: 'OBS\n未接続',
			noPlugin: 'OBSの\nプラグインなし',
			auth: 'パスワード\n違い',
			clear: '印を\n消す',
			marked: (n, p) => `印 ${n}/${p}`,
			waiting: '待機中',
			left: '左', right: '右', plus: '＋1',
			undo: '直前の\n＋1を取消', nothingToUndo: '取り消す\n点なし',
			next: '次の試合', hold: '長押しで開始', emptyDraft: '下書きが\n空です', holding: 'そのまま…',
			decided: '決着',
			feeds: { player: '左の選手', player2: '右の選手', spectator: '観戦' },
			onAir: '配信中', notSet: '未設定', toSwitch: '押すと切替',
			noMatch: '試合なし',
			nameMask: '名前\nモザイク', selectionCover: '選択\nカバー', on: 'オン', off: 'オフ',
			scopeFixed: '技のみ', scopeFull: '全体', withScope: (state, s) => `${state}・${s}`,
			marker: '見どころ', markerReady: '押すと記録', markerChapter: '録画に章も入る',
			markerIdle: '配信・録画中\nに使えます', saved: '記録しました',
			counter: 'カウンター',
			clearLists: '一覧を\n消去', listsCleared: '次の見せ合い\nまで消去中',
			win: '勝ち', loss: '負け', draw: '引き分け', resultUndo: '勝敗を\n1つ戻す', noResultUndo: '戻す勝敗\nなし',
			today: (w, l, d) => `本日 ${w}勝${l}敗` + (d > 0 ? `${d}分` : ''),
	  };

// ------------------------------------------------------------------------------------------------ Stream Deck
const keys = new Map(); // context -> { action, slot }
let globals = { host: '127.0.0.1', port: 4455, password: '' };
const sd = new WebSocket(`ws://127.0.0.1:${args.port}`);

function sdSend(msg) {
	if (sd.readyState === WebSocket.OPEN)
		sd.send(JSON.stringify(msg));
}

sd.addEventListener('open', () => {
	sdSend({ event: args.registerEvent, uuid: args.pluginUUID });
	sdSend({ event: 'getGlobalSettings', context: args.pluginUUID });
});
sd.addEventListener('close', () => process.exit(0));
sd.addEventListener('message', (ev) => {
	let m;
	try {
		m = JSON.parse(ev.data);
	} catch {
		return;
	}
	onStreamDeck(m);
});

function inUse(except, action, field) {
	const used = new Set();
	for (const [ctx, k] of keys)
		if (ctx !== except && k.action === action && k[field])
			used.add(k[field]);
	return used;
}

// A new key without settings takes the first value no other key of its kind has, so keys dragged in one after
// another get 1..6 (相手のポケモン), left then right (+1), and the three feeds in order.
const AUTO = {
	[ACTION_SLOT]: { field: 'slot', values: [1, 2, 3, 4, 5, 6] },
	[ACTION_SCORE]: { field: 'side', values: ['left', 'right'] },
	[ACTION_FEED]: { field: 'feed', values: ['player', 'player2', 'spectator'] },
	[ACTION_RECORD]: { field: 'result', values: ['win', 'loss', 'draw', 'undo'] },
};

function settingOf(action, settings) {
	const a = AUTO[action];
	if (!a)
		return undefined;
	const v = a.field === 'slot' ? Number(settings.slot) || 0 : settings[a.field];
	return a.values.includes(v) ? v : undefined;
}

function onStreamDeck(m) {
	const { event, context, action, payload } = m;
	switch (event) {
		case 'willAppear': {
			const settings = (payload && payload.settings) || {};
			const k = { action };
			const auto = AUTO[action];
			if (auto) {
				let v = settingOf(action, settings);
				if (v === undefined) {
					const used = inUse(context, action, auto.field);
					v = auto.values.find((x) => !used.has(x)) || auto.values[0];
					sdSend({ event: 'setSettings', context, payload: { ...settings, [auto.field]: v } });
				}
				k[auto.field] = v;
			}
			keys.set(context, k);
			draw(context);
			obs.wake();
			break;
		}
		case 'willDisappear':
			keys.delete(context);
			break;
		case 'didReceiveSettings':
			if (keys.has(context)) {
				const k = keys.get(context);
				const auto = AUTO[k.action];
				const v = auto ? settingOf(k.action, payload.settings || {}) : undefined;
				if (v !== undefined)
					k[auto.field] = v;
				draw(context);
			}
			break;
		case 'didReceiveGlobalSettings': {
			const s = (payload && payload.settings) || {};
			const next = {
				host: s.host || '127.0.0.1',
				port: Number(s.port) || 4455,
				password: s.password || '',
			};
			const changed = JSON.stringify(next) !== JSON.stringify(globals);
			globals = next;
			if (changed)
				obs.restart();
			else
				obs.wake();
			break;
		}
		case 'keyDown':
			onKeyDown(context);
			break;
		case 'keyUp':
			onKeyUp(context);
			break;
		case 'propertyInspectorDidAppear':
		case 'sendToPlugin':
			sdSend({ event: 'sendToPropertyInspector', context, payload: { status: obs.statusText() } });
			break;
		default:
			break;
	}
}

// ------------------------------------------------------------------------------------------------ key images
const view = { revision: 0, available: false, reason: '', picks: 3, marked: 0, complete: false, images: {} };

// A big grey number or word with up to two lines below it (connection problems, waiting).
function svgKey(big, small) {
	const lines = String(small || '').split('\n');
	const out = [];
	if (big)
		out.push([big, small ? 66 : 92, 48, '#9AA3AE']);
	lines.forEach((line, i) => out.push([line, (big ? 98 : 78 - (lines.length - 1) * 12) + i * 24, 20, '#C9D1DA', 600]));
	return svg(out);
}

function clearKeyImage() {
	const sub = view.available ? T.marked(view.marked, view.picks) : T.waiting;
	const font = "font-family=\"Hiragino Sans, 'Yu Gothic UI', 'Segoe UI', sans-serif\"";
	const col = view.marked > 0 ? '#FFC83D' : '#9AA3AE';
	const [a, b] = T.clear.split('\n');
	const svg =
		`<svg xmlns="http://www.w3.org/2000/svg" width="144" height="144" viewBox="0 0 144 144">` +
		`<rect width="144" height="144" fill="#141A24"/>` +
		`<text x="72" y="50" ${font} font-size="28" font-weight="700" fill="#E6EAF0" text-anchor="middle">${a}</text>` +
		`<text x="72" y="84" ${font} font-size="28" font-weight="700" fill="#E6EAF0" text-anchor="middle">${b}</text>` +
		`<text x="72" y="124" ${font} font-size="20" font-weight="600" fill="${col}" text-anchor="middle">${sub}</text></svg>`;
	return 'data:image/svg+xml;charset=utf8,' + encodeURIComponent(svg);
}

// ------------------------------------------------------------------------------------------------ 大会 keys
const tview = { loaded: false }; // GetDeckKeys .tournament
const hints = new Map(); // context -> { text, until } shown for a moment over the key (long press, refusals)
const FONT = "font-family=\"Hiragino Sans, 'Yu Gothic UI', 'Segoe UI', sans-serif\"";
const ACCENT = { left: '#4FA3FF', right: '#FF6B6B' };

function esc(s) {
	return String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
}

// Rough width of a line in em: Japanese and other wide characters 1, Latin capitals 0.68, other Latin 0.56.
function emWidth(text) {
	let w = 0;
	for (const ch of String(text))
		w += ch.codePointAt(0) > 0x2000 ? 1 : /[A-Z0-9]/.test(ch) ? 0.68 : 0.56;
	return w;
}

const ROOM = 128; // usable width of a 144-pixel key
const MIN_SIZE = 12;

// A line made to fit the key: smaller when long, and cut with "…" if still too wide at the smallest size.
function fitLine(text, size, room = ROOM) {
	let t = String(text);
	const fits = (x, sz) => emWidth(x) * sz <= room;
	if (fits(t, size))
		return [t, size];
	const sz = Math.max(MIN_SIZE, Math.floor(room / emWidth(t)));
	if (fits(t, sz))
		return [t, sz];
	const chars = [...t];
	while (chars.length > 1 && !fits(chars.join('') + '…', MIN_SIZE))
		chars.pop();
	return [chars.join('') + '…', MIN_SIZE];
}

// lines: [text, y, size, colour, weight?]; opts: { bg, border }. Every line is made to fit the key.
function svg(lines, opts = {}) {
	let body = `<rect width="144" height="144" fill="${opts.bg || '#141A24'}"/>`;
	if (opts.border)
		body += `<rect x="4" y="4" width="136" height="136" rx="12" fill="none" stroke="${opts.border}" stroke-width="8"/>`;
	const room = opts.border ? ROOM - 8 : ROOM;
	for (const [raw, y, want, colour, weight] of lines) {
		if (raw === '' || raw === undefined)
			continue;
		const [text, size] = fitLine(raw, want, room);
		body += `<text x="72" y="${y}" ${FONT} font-size="${size}" font-weight="${weight || 700}" fill="${colour}" text-anchor="middle">${esc(text)}</text>`;
	}
	return 'data:image/svg+xml;charset=utf8,' +
		encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" width="144" height="144" viewBox="0 0 144 144">${body}</svg>`);
}

// Two lines of text centred around y.
function twoLines(text, y, size, colour, weight) {
	const [a, b] = String(text).split('\n');
	return b === undefined ? [[a, y + size / 3, size, colour, weight]] : [[a, y - size * 0.25, size, colour, weight], [b, y + size * 0.95, size, colour, weight]];
}

// A name on one line: smaller when long, cut with "…" past 7 characters.
function nameLine(name, y, colour) {
	const chars = [...String(name || '')];
	const text = chars.length > 7 ? chars.slice(0, 6).join('') + '…' : chars.join('');
	const size = chars.length <= 5 ? 24 : 19;
	return [text, y, size, colour, 700];
}

// A reason from OBS as one line: svg() makes it fit (smaller, then cut).
function shortReason(r) {
	return String(r || '');
}

// A reason from OBS on two lines when it is long (split at a space, or in the middle for Japanese).
function reasonLines(r) {
	const t = String(r || '');
	if (emWidth(t) <= 9)
		return t;
	const words = t.split(' ');
	if (words.length > 1) {
		let best = 1;
		let diff = Infinity;
		for (let i = 1; i < words.length; i++) {
			const d = Math.abs(emWidth(words.slice(0, i).join(' ')) - emWidth(words.slice(i).join(' ')));
			if (d < diff) {
				diff = d;
				best = i;
			}
		}
		return words.slice(0, best).join(' ') + '\n' + words.slice(best).join(' ');
	}
	const chars = [...t];
	const half = Math.ceil(chars.length / 2);
	return chars.slice(0, half).join('') + '\n' + chars.slice(half).join('');
}

function tournamentImage(k) {
	const v = tview;
	const grey = '#5C6672';
	switch (k.action) {
		case ACTION_SCORE: {
			const left = k.side !== 'right';
			const accent = ACCENT[left ? 'left' : 'right'];
			const label = `${left ? T.left : T.right} ${T.plus}`;
			if (!v.hasCurrent)
				return svg([[label, 34, 22, grey], ...twoLines(T.noMatch, 86, 22, grey)]);
			const blocked = !!v.scoreBlock;
			const name = left ? v.left : v.right;
			const score = left ? v.leftScore : v.rightScore;
			return svg(
				[
					[label, 30, 20, blocked ? grey : accent],
					nameLine(name, 60, blocked ? '#8B95A1' : '#E6EAF0'),
					[String(score), 112, 48, blocked ? '#8B95A1' : '#FFFFFF'],
					[v.complete ? T.decided : blocked ? shortReason(v.scoreBlock) : '', 136, 15, v.complete ? '#FFC83D' : '#C9D1DA', 600],
				],
				{ border: v.complete ? '#FFC83D' : blocked ? undefined : accent },
			);
		}
		case ACTION_UNDO:
			return v.undo ? svg(twoLines(T.undo, 72, 24, '#E6EAF0')) : svg(twoLines(T.nothingToUndo, 72, 22, grey));
		case ACTION_NEXT: {
			if (!v.draftReady)
				return svg([[T.next, 34, 22, grey], ...twoLines(T.emptyDraft, 86, 20, grey)]);
			const decided = v.hasCurrent && v.complete;
			return svg(
				[
					[T.next, 26, 18, decided ? '#FFC83D' : '#9AA3AE'],
					nameLine(v.draftLeft, 54, '#E6EAF0'),
					['vs', 76, 14, '#9AA3AE', 600],
					nameLine(v.draftRight, 102, '#E6EAF0'),
					[T.hold, 130, 14, '#9AA3AE', 600],
				],
				{ border: decided ? '#FFC83D' : undefined },
			);
		}
		case ACTION_FEED: {
			const f = (v.feeds || []).find((x) => x.feed === k.feed) || {};
			const label = T.feeds[k.feed] || k.feed;
			if (!f.set)
				return svg([[label, 64, 24, grey], [T.notSet, 100, 18, grey, 600]]);
			if (f.on)
				return svg([[label, 64, 24, '#FFFFFF'], [T.onAir, 100, 18, '#FFFFFF', 600]], { bg: '#2F6FDE' });
			return svg([[label, 64, 24, '#E6EAF0'], [T.toSwitch, 100, 16, '#9AA3AE', 600]]);
		}
		default:
			return svg([['?', 80, 40, grey]]);
	}
}

// ------------------------------------------------------------------------------------------------ 個人配信 keys
const pview = {}; // GetDeckKeys .personal

// scope: the selection cover's range set in OBS (技のみ / 全体), shown after on / off.
function toggleImage(label, on, offWarns, scope) {
	const state = (s) => (scope ? T.withScope(s, scope) : s);
	if (on)
		return svg([...twoLines(label, 56, 24, '#FFFFFF'), [state(T.on), 120, 22, '#FFFFFF']], { bg: '#2F6FDE' });
	// 名前モザイク is normally on: off is shown as a warning (names are visible on stream).
	return svg([...twoLines(label, 56, 24, offWarns ? '#E6EAF0' : '#9AA3AE'), [state(T.off), 120, 22, offWarns ? '#FFC83D' : '#9AA3AE']],
		{ border: offWarns ? '#FFC83D' : undefined });
}

function personalImage(k) {
	const v = pview;
	const grey = '#5C6672';
	switch (k.action) {
		case ACTION_MASK:
			return toggleImage(T.nameMask, !!v.nameMask, true);
		case ACTION_COVER: {
			const scope = v.selectionScope === 'fixed' ? T.scopeFixed : v.selectionScope === 'full' ? T.scopeFull : '';
			return toggleImage(T.selectionCover, !!v.selectionCover, false, scope);
		}
		case ACTION_MARKER:
			if (!v.markerReady)
				return svg([[T.marker, 46, 26, grey], ...twoLines(T.markerIdle, 94, 18, grey, 600)]);
			return svg([[T.marker, 56, 28, '#E6EAF0'], [T.markerReady, 92, 18, '#9AA3AE', 600],
				[v.recording ? T.markerChapter : '', 118, 14, '#9AA3AE', 600]], { border: '#4FA3FF' });
		case ACTION_COUNTER: {
			const c = v.counter || {};
			if (!c.available)
				return svg([[T.counter, 40, 22, grey], ...twoLines(reasonLines(c.reason), 92, 18, grey, 600)]);
			return svg([nameLine(c.name || T.counter, 36, '#9AA3AE'), [String(c.value || 0), 104, 52, '#FFFFFF']]);
		}
		case ACTION_CLEARLISTS:
			if (v.listsCleared)
				return svg([...twoLines(T.clearLists, 46, 22, '#E6EAF0'), ...twoLines(T.listsCleared, 104, 15, '#FFC83D', 600)],
					{ border: '#FFC83D' });
			return svg(twoLines(T.clearLists, 72, 28, '#E6EAF0'));
		case ACTION_RECORD: {
			const r = v.record || {};
			const label = k.result === 'loss' ? T.loss : k.result === 'draw' ? T.draw : k.result === 'undo' ? T.resultUndo.replace('\n', '') : T.win;
			// Not counting (no 勝敗 source on air, or no tally yet): the label and why, on two lines.
			if (!r.available)
				return svg([[label, 46, k.result === 'undo' ? 20 : 34, grey], ...twoLines(reasonLines(r.reason), 98, 17, grey, 600)]);
			const today = T.today(r.wins, r.losses, r.draws || 0);
			if (k.result === 'undo') {
				if (!r.undo)
					return svg([...twoLines(T.noResultUndo, 60, 20, grey), [today, 124, 15, grey, 600]]);
				return svg([...twoLines(T.resultUndo, 60, 22, '#E6EAF0'), [today, 124, 15, '#9AA3AE', 600]]);
			}
			const accent = k.result === 'loss' ? ACCENT.right : k.result === 'draw' ? '#9AA3AE' : ACCENT.left;
			return svg([[label, 70, k.result === 'draw' ? 36 : 44, '#FFFFFF'], [today, 116, 18, '#C9D1DA', 600]], { border: accent });
		}
		default:
			return svg([['?', 80, 40, grey]]);
	}
}

// What DeckKeyAction gets for a key.
function keyAction(k) {
	switch (k.action) {
		case ACTION_SLOT:
			return { action: 'opp-mark', slot: k.slot };
		case ACTION_CLEAR:
			return { action: 'opp-clear' };
		case ACTION_SCORE:
			return { action: k.side === 'right' ? 'score-right' : 'score-left' };
		case ACTION_UNDO:
			return { action: 'undo' };
		case ACTION_NEXT:
			return { action: 'next' };
		case ACTION_FEED:
			return { action: 'feed-' + k.feed };
		case ACTION_MASK:
			return { action: 'name-mask' };
		case ACTION_COVER:
			return { action: 'selection-cover' };
		case ACTION_MARKER:
			return { action: 'marker' };
		case ACTION_COUNTER:
			return { action: 'counter-plus' };
		case ACTION_CLEARLISTS:
			return { action: 'clear-lists' };
		case ACTION_RECORD:
			return { action: 'result-' + (k.result || 'win') };
		default:
			return null;
	}
}

const needsHold = (k) => k.action === ACTION_NEXT;
const pendingResults = new Map(); // seq -> context

function hint(context, text, ms = 1600) {
	hints.set(context, { text, until: Date.now() + ms });
	draw(context);
	setTimeout(() => draw(context), ms + 20);
}

async function runKey(context) {
	const k = keys.get(context);
	const request = k && keyAction(k);
	if (!request)
		return;
	if (!obs.ready || obs.problem) {
		sdSend({ event: 'showAlert', context });
		obs.wake();
		return;
	}
	try {
		const resp = await obs.vendor('DeckKeyAction', request);
		if (resp.ok)
			pendingResults.set(resp.seq, context);
		else
			sdSend({ event: 'showAlert', context });
	} catch (e) {
		console.error('key:', e.message);
		sdSend({ event: 'showAlert', context });
	}
}

function onKeyDown(context) {
	const k = keys.get(context);
	if (!k)
		return;
	if (!needsHold(k)) {
		runKey(context);
		return;
	}
	// Long press: runs once the key has been held for HOLD_MS; released earlier, it only says so.
	k.held = setTimeout(() => {
		k.held = null;
		hints.delete(context);
		draw(context);
		runKey(context);
	}, HOLD_MS);
	hint(context, T.holding, HOLD_MS + 200);
}

function onKeyUp(context) {
	const k = keys.get(context);
	if (!k || !k.held)
		return;
	clearTimeout(k.held);
	k.held = null;
	hint(context, T.hold);
}

function onResult(e) {
	const context = pendingResults.get(e.seq);
	pendingResults.delete(e.seq);
	if (!context)
		return;
	if (!e.accepted) {
		sdSend({ event: 'showAlert', context });
		if (e.message)
			hint(context, reasonLines(e.message), 2500);
	} else if ((keys.get(context) || {}).action === ACTION_MARKER) {
		// Nothing else on the key changes: say it was saved.
		hint(context, T.saved, 1200);
	}
	obs.refresh(false);
}

const lastImage = new Map(); // context -> image last sent (Stream Deck redraws only what changed)

function draw(context) {
	const k = keys.get(context);
	if (!k)
		return;
	// Not connected, wrong password, or connected to an OBS without the plugin.
	const problem = obs.ready ? obs.problem : obs.problem || T.offline;
	let image;
	const h = hints.get(context);
	if (h && h.until <= Date.now())
		hints.delete(context);
	if (problem)
		image = svgKey(k.action === ACTION_SLOT ? String(k.slot) : '', problem);
	else if (hints.has(context))
		image = svg(twoLines(hints.get(context).text, 76, 20, '#FFC83D'));
	else if (!OPPONENT_ACTIONS.includes(k.action))
		image = !tview.loaded ? svgKey('', T.waiting) : PERSONAL_ACTIONS.includes(k.action) ? personalImage(k) : tournamentImage(k);
	else if (k.action === ACTION_CLEAR)
		image = clearKeyImage();
	else
		image = view.images[k.slot] || svgKey(String(k.slot), T.waiting);
	if (lastImage.get(context) === image)
		return;
	lastImage.set(context, image);
	sdSend({ event: 'setImage', context, payload: { image, target: 0 } });
}

function drawAll() {
	for (const ctx of keys.keys())
		draw(ctx);
}

// GetDeckKeys: .opponent (the six keys, images only when they changed) and .tournament.
function apply(resp) {
	if (!resp || resp.ok === false)
		return;
	const o = resp.opponent || {};
	view.revision = o.revision || 0;
	view.available = !!o.available;
	view.reason = o.reason || '';
	view.picks = o.picks || 3;
	view.marked = o.marked || 0;
	view.complete = !!o.complete;
	if (o.images && Array.isArray(o.slots))
		for (const s of o.slots)
			if (s.image)
				view.images[s.slot] = s.image;
	Object.assign(tview, resp.tournament || {}, { loaded: true });
	for (const key of Object.keys(pview))
		delete pview[key];
	Object.assign(pview, resp.personal || {});
	drawAll();
}

// ------------------------------------------------------------------------------------------------ obs-websocket
class Obs {
	constructor() {
		this.ws = null;
		this.ready = false;
		this.problem = '';
		this.pending = new Map();
		this.seq = 0;
		this.retry = null;
		this.poll = null;
		this.busy = false;
	}

	statusText() {
		if (this.ready)
			return english ? `Connected to OBS (${globals.host}:${globals.port})` : `OBS に接続中（${globals.host}:${globals.port}）`;
		return (this.problem || T.offline).replace('\n', '');
	}

	wake() {
		if (!this.ws && !this.retry && keys.size > 0)
			this.connect();
	}

	restart() {
		this.close();
		this.wake();
	}

	close() {
		clearTimeout(this.retry);
		this.retry = null;
		clearInterval(this.poll);
		this.poll = null;
		if (this.ws) {
			const ws = this.ws;
			this.ws = null;
			try {
				ws.close();
			} catch {}
		}
		this.ready = false;
		for (const [, p] of this.pending)
			p.reject(new Error('closed'));
		this.pending.clear();
	}

	lost(problem) {
		this.close();
		this.problem = problem;
		view.images = {};
		drawAll();
		if (keys.size > 0)
			this.retry = setTimeout(() => {
				this.retry = null;
				this.connect();
			}, RETRY_MS);
	}

	connect() {
		let ws;
		try {
			ws = new WebSocket(`ws://${globals.host}:${globals.port}`, 'obswebsocket.json');
		} catch (e) {
			this.lost(T.offline);
			return;
		}
		this.ws = ws;
		ws.addEventListener('message', (ev) => {
			if (this.ws === ws)
				this.onMessage(ws, ev.data);
		});
		ws.addEventListener('close', (ev) => {
			if (this.ws !== ws)
				return;
			// 4009: authentication failed
			this.lost(ev.code === 4009 ? T.auth : T.offline);
		});
		ws.addEventListener('error', () => {});
	}

	onMessage(ws, data) {
		let m;
		try {
			m = JSON.parse(data);
		} catch {
			return;
		}
		const d = m.d || {};
		if (m.op === 0) {
			// Hello: identify, with the password when the server asks for one.
			const identify = { rpcVersion: 1, eventSubscriptions: VENDOR_EVENTS };
			if (d.authentication) {
				const sha = (s) => crypto.createHash('sha256').update(s).digest('base64');
				identify.authentication = sha(sha(globals.password + d.authentication.salt) + d.authentication.challenge);
			}
			ws.send(JSON.stringify({ op: 1, d: identify }));
		} else if (m.op === 2) {
			this.ready = true;
			this.problem = '';
			drawAll();
			this.refresh(true);
			this.poll = setInterval(() => this.refresh(false), POLL_MS);
		} else if (m.op === 5) {
			const e = d.eventData || {};
			if (d.eventType !== 'VendorEvent' || e.vendorName !== VENDOR)
				return;
			if (e.eventType === 'DeckKeysChanged')
				this.refresh(false);
			else if (e.eventType === 'DeckKeyResult')
				onResult(e.eventData || {});
		} else if (m.op === 7) {
			const p = this.pending.get(d.requestId);
			if (!p)
				return;
			this.pending.delete(d.requestId);
			const st = d.requestStatus || {};
			if (st.result)
				p.resolve(((d.responseData || {}).responseData) || {});
			else
				p.reject(Object.assign(new Error(st.comment || `code ${st.code}`), { code: st.code }));
		}
	}

	vendor(requestType, requestData) {
		return new Promise((resolve, reject) => {
			if (!this.ws || !this.ready)
				return reject(new Error('not connected'));
			const requestId = String(++this.seq);
			this.pending.set(requestId, { resolve, reject });
			this.ws.send(
				JSON.stringify({
					op: 6,
					d: {
						requestType: 'CallVendorRequest',
						requestId,
						requestData: { vendorName: VENDOR, requestType, requestData },
					},
				}),
			);
			setTimeout(() => {
				if (this.pending.delete(requestId))
					reject(new Error('timeout'));
			}, 5000);
		});
	}

	vendorMissing(e) {
		// 600-range codes: the vendor or request is missing (OBS plugin not loaded or too old).
		if (e.code >= 600 && e.code < 700 && this.problem !== T.noPlugin) {
			this.problem = T.noPlugin;
			view.images = {};
			view.revision = 0;
			drawAll();
		}
	}

	// force: ask for the images even if they have not changed (after connecting).
	async refresh(force) {
		if (!this.ready || this.busy || keys.size === 0)
			return;
		this.busy = true;
		try {
			const resp = await this.vendor('GetDeckKeys', {
				size: KEY_SIZE,
				knownImages: force ? 0 : view.revision,
			});
			apply(resp);
			if (this.problem) {
				this.problem = '';
				drawAll();
			}
		} catch (e) {
			this.vendorMissing(e);
		} finally {
			this.busy = false;
		}
	}
}

const obs = new Obs();
