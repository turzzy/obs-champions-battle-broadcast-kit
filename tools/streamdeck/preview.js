#!/usr/bin/env node
// Draws every state of every Stream Deck key into one HTML page, in Japanese and English, to review the wording
// and the look without OBS or a Stream Deck:
//
//     node tools/streamdeck/preview.js [out.html]   (default: build_streamdeck/key-preview.html)
//
// The keys are drawn by the plugin's own code (bin/plugin.js, run without connecting). The opponent's six with
// icons are drawn by the OBS plugin; here they appear with the reasons the OBS plugin writes on them.
'use strict';

const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const HERE = __dirname;
const ROOT = path.join(HERE, '..', '..');
const PLUGIN_JS = path.join(HERE, 'com.champions-battle-broadcast-kit.deck.sdPlugin', 'bin', 'plugin.js');
const out = process.argv[2] || path.join(ROOT, 'build_streamdeck', 'key-preview.html');

// English of the OBS plugin's texts shown on the keys.
const en = new Map(
	fs.readFileSync(path.join(ROOT, 'data', 'locale', 'en-US.tsv'), 'utf8')
		.split('\n')
		.filter((l) => l && !l.startsWith('#'))
		.map((l) => l.split('\t')),
);

function load(language) {
	class FakeSocket {
		addEventListener() {}
		send() {}
	}
	const context = vm.createContext({
		require,
		console,
		setTimeout: () => 0,
		setInterval: () => 0,
		clearTimeout() {},
		clearInterval() {},
		WebSocket: FakeSocket,
		process: { argv: ['node', 'plugin.js', '-port', '0', '-info', JSON.stringify({ application: { language } })], exit() {} },
	});
	const expose = `;globalThis.__deck = { T, svg, svgKey, emWidth, twoLines, shortReason, tournamentImage, personalImage,
		clearKeyImage, view, tview, pview, A: { ACTION_SLOT, ACTION_CLEAR, ACTION_SCORE, ACTION_UNDO, ACTION_NEXT,
		ACTION_FEED, ACTION_MASK, ACTION_COVER, ACTION_MARKER, ACTION_COUNTER, ACTION_CLEARLISTS, ACTION_RECORD } };`;
	vm.runInContext(fs.readFileSync(PLUGIN_JS, 'utf8') + expose, context, { filename: PLUGIN_JS });
	return context.__deck;
}

// An opponent key without an icon as the OBS plugin draws it (deck-keys.cpp keyImage): the number, then the reason
// in small type wrapped over up to three lines. Approximated here with the plugin's SVG.
function obsReasonKey(d, slot, text) {
	const room = 128 / 18; // em per line at 18 px
	const lines = [];
	let line = '';
	const tokens = /\s/.test(text) ? text.split(/(\s+)/) : [...text];
	for (const tok of tokens) {
		if (line && d.emWidth((line + tok).trim()) > room) {
			lines.push(line.trim());
			line = tok.trim() ? tok : '';
		} else {
			line += tok;
		}
	}
	if (line.trim())
		lines.push(line.trim());
	const shown = lines.slice(0, 3);
	if (lines.length > 3)
		shown[2] = shown[2] + '…';
	return d.svg([[String(slot), 58, 44, '#8B95A1'], ...shown.map((l, i) => [l, 90 + i * 22, 18, '#8B95A1', 400])]);
}

// Each case: [section, what it shows, (deck, tr) => image]. tr() gives the OBS plugin's text in the language.
const OBS_TOURNAMENT = {
	loaded: true, hasCurrent: true, left: 'アオ', right: 'ミドリ', leftScore: 1, rightScore: 0, complete: false,
	scoreBlock: '', undo: true, draftLeft: 'シロ', draftRight: 'クロ', draftReady: true,
	feeds: [{ feed: 'player', on: true, set: true }, { feed: 'player2', on: false, set: true }, { feed: 'spectator', on: false, set: false }],
};
const OBS_PERSONAL = {
	nameMask: true, selectionCover: false, selectionScope: 'full', markerReady: true, recording: true, listsCleared: false,
	counter: { available: true, name: '色違い', value: 12 },
	record: { available: true, wins: 7, losses: 3, undo: true },
};

function cases() {
	const t = (patch) => (d) => Object.assign(d.tview, OBS_TOURNAMENT, patch);
	const p = (patch) => (d) => Object.assign(d.pview, JSON.parse(JSON.stringify(OBS_PERSONAL)), patch);
	const key = (action, extra) => (d) => Object.assign({ action: d.A[action] }, extra);
	const tk = (state, action, extra) => (d) => (t(state)(d), d.tournamentImage(key(action, extra)(d)));
	const pk = (state, action, extra) => (d) => (p(state)(d), d.personalImage(key(action, extra)(d)));
	const reason = (slot, text) => (d, tr) => obsReasonKey(d, slot, tr(text));
	return [
		['接続', 'OBS につながっていない', (d) => d.svgKey('1', d.T.offline)],
		['接続', 'OBS に対戦配信のプラグインがない', (d) => d.svgKey('1', d.T.noPlugin)],
		['接続', 'パスワード違い', (d) => d.svgKey('1', d.T.auth)],
		['接続', 'つながった直後（状態の読み込み前）', (d) => d.svgKey('', d.T.waiting)],
		['相手の選出', '相手のキー：見せ合い待ち（OBS が描く）', reason(2, '見せ合い待ち')],
		['相手の選出', '相手のキー：一覧を消去中（OBS が描く）', reason(2, '一覧を消去中')],
		['相手の選出', '相手のキー：自動表示がオフ（OBS が描く）', reason(2, '選出一覧の自動表示がオフです')],
		['相手の選出', '相手のキー：右の選手の画面から出る設定（OBS が描く）', reason(2, '右の選手の画面から自動で出ます')],
		['相手の選出', '相手のキー：長い理由のとき（OBS が描く。全文はドック）', reason(2, '今は使えません（ドック参照）')],
		['相手の選出', '印を消す：印なし', (d) => (Object.assign(d.view, { available: true, marked: 0, picks: 3 }), d.clearKeyImage())],
		['相手の選出', '印を消す：2つに印', (d) => (Object.assign(d.view, { available: true, marked: 2, picks: 3 }), d.clearKeyImage())],
		['相手の選出', '印を消す：見せ合い待ち', (d) => (Object.assign(d.view, { available: false, marked: 0 }), d.clearKeyImage())],
		['大会', '＋1（左）', tk({}, 'ACTION_SCORE', { side: 'left' })],
		['大会', '＋1（右）', tk({}, 'ACTION_SCORE', { side: 'right' })],
		['大会', '＋1：決着した', tk({ complete: true, leftScore: 2 }, 'ACTION_SCORE', { side: 'left' })],
		['大会', '＋1：大会ソフトで採点中', (d, tr) => tk({ scoreBlock: tr('大会ソフトで採点中') }, 'ACTION_SCORE', { side: 'left' })(d)],
		['大会', '＋1：本番に対象がない', (d, tr) => tk({ scoreBlock: tr('本番に対象がありません') }, 'ACTION_SCORE', { side: 'left' })(d)],
		['大会', '＋1：放送中の試合なし', tk({ hasCurrent: false }, 'ACTION_SCORE', { side: 'left' })],
		['大会', '取消：取り消せる', tk({}, 'ACTION_UNDO')],
		['大会', '取消：取り消す点なし', tk({ undo: false }, 'ACTION_UNDO')],
		['大会', '次の試合：下書きあり', tk({}, 'ACTION_NEXT')],
		['大会', '次の試合：今の試合が決着（黄色の枠）', tk({ complete: true }, 'ACTION_NEXT')],
		['大会', '次の試合：下書きが空', tk({ draftReady: false }, 'ACTION_NEXT')],
		['大会', '次の試合：押している間', (d) => d.svg(d.twoLines(d.T.holding, 76, 20, '#FFC83D'))],
		['大会', '次の試合：短く離したとき', (d) => d.svg(d.twoLines(d.T.hold, 76, 20, '#FFC83D'))],
		['大会', '映像：配信中', tk({}, 'ACTION_FEED', { feed: 'player' })],
		['大会', '映像：押すと切替', tk({}, 'ACTION_FEED', { feed: 'player2' })],
		['大会', '映像：未設定', tk({}, 'ACTION_FEED', { feed: 'spectator' })],
		['個人配信', '名前モザイク：オン（ふだん）', pk({}, 'ACTION_MASK')],
		['個人配信', '名前モザイク：オフ（名前が見えている）', pk({ nameMask: false }, 'ACTION_MASK')],
		['個人配信', '選択カバー：オフ（ふだん。OBS の隠す範囲が全体）', pk({}, 'ACTION_COVER')],
		['個人配信', '選択カバー：オン（OBS の隠す範囲が全体）', pk({ selectionCover: true }, 'ACTION_COVER')],
		['個人配信', '選択カバー：オン（OBS の隠す範囲が技のみ）', pk({ selectionCover: true, selectionScope: 'fixed' }, 'ACTION_COVER')],
		['個人配信', '見どころ：録画中', pk({}, 'ACTION_MARKER')],
		['個人配信', '見どころ：配信だけ', pk({ recording: false }, 'ACTION_MARKER')],
		['個人配信', '見どころ：配信・録画していない', pk({ markerReady: false }, 'ACTION_MARKER')],
		['個人配信', '見どころ：押したあと', (d) => d.svg(d.twoLines(d.T.saved, 76, 20, '#FFC83D'))],
		['個人配信', 'カウンター', pk({}, 'ACTION_COUNTER')],
		['個人配信', 'カウンター：本番にない', (d, tr) => pk({ counter: { available: false, reason: tr('本番に対象がありません') } }, 'ACTION_COUNTER')(d)],
		['個人配信', 'カウンター：本番に複数', (d, tr) => pk({ counter: { available: false, reason: tr('対象が複数あります') } }, 'ACTION_COUNTER')(d)],
		['個人配信', '一覧を消去', pk({}, 'ACTION_CLEARLISTS')],
		['個人配信', '一覧を消去：消去中', pk({ listsCleared: true }, 'ACTION_CLEARLISTS')],
		['個人配信', '今日の勝敗：勝ち', pk({}, 'ACTION_RECORD', { result: 'win' })],
		['個人配信', '今日の勝敗：負け', pk({}, 'ACTION_RECORD', { result: 'loss' })],
		['個人配信', '今日の勝敗：引き分け', pk({}, 'ACTION_RECORD', { result: 'draw' })],
		['個人配信', '今日の勝敗：引き分けが1つある', pk({ record: { available: true, wins: 7, losses: 3, draws: 1, undo: true } }, 'ACTION_RECORD', { result: 'win' })],
		['個人配信', '今日の勝敗：直前を戻す', pk({}, 'ACTION_RECORD', { result: 'undo' })],
		['個人配信', '今日の勝敗：戻すものなし', pk({ record: { available: true, wins: 0, losses: 0, undo: false } }, 'ACTION_RECORD', { result: 'undo' })],
		['個人配信', '今日の勝敗：集計前', (d, tr) => pk({ record: { available: false, reason: tr('集計前') } }, 'ACTION_RECORD', { result: 'win' })(d)],
		['個人配信', '今日の勝敗：本番にない', (d, tr) => pk({ record: { available: false, reason: tr('本番に対象がありません') } }, 'ACTION_RECORD', { result: 'loss' })(d)],
	];
}

const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const decks = { ja: load('ja'), en: load('en') };
const tr = { ja: (s) => s, en: (s) => en.get(s) || s };
const missing = new Set();
const trEn = (s) => {
	if (!en.has(s))
		missing.add(s);
	return tr.en(s);
};

let html = `<!doctype html><html lang="ja"><head><meta charset="utf-8"><title>Stream Deck キーの一覧</title><style>
body{margin:0;padding:20px 24px;background:#1b1f26;color:#d8dde4;font:13px -apple-system,'Hiragino Sans','Segoe UI',sans-serif}
h1{font-size:18px;margin:0 0 4px}p{color:#9aa3ae;margin:0 0 16px}h2{font-size:15px;margin:24px 0 8px;border-bottom:1px solid #333a45;padding-bottom:4px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:12px}
.card{background:#232934;border-radius:8px;padding:10px}.card .what{color:#c9d1da;margin-bottom:8px;min-height:2.6em}
.pair{display:flex;gap:10px}.pair figure{margin:0;text-align:center;color:#7d8794;font-size:11px}
.pair img{width:96px;height:96px;border-radius:12px;display:block;margin-bottom:3px;background:#000}
</style></head><body><h1>Stream Deck キーの一覧</h1>
<p>キーに出るすべての状態です（左：日本語、右：英語）。文言を見直すときの一覧で、プラグインのコードで描いています。名前・点・成績は例です。</p>`;
let section = '';
for (const [sec, what, fn] of cases()) {
	if (sec !== section) {
		html += `${section ? '</div>' : ''}<h2>${esc(sec)}</h2><div class="grid">`;
		section = sec;
	}
	const ja = fn(decks.ja, tr.ja);
	const enImg = fn(decks.en, trEn);
	html += `<div class="card"><div class="what">${esc(what)}</div><div class="pair">` +
		`<figure><img src="${esc(ja)}" alt=""><figcaption>日本語</figcaption></figure>` +
		`<figure><img src="${esc(enImg)}" alt=""><figcaption>English</figcaption></figure></div></div>`;
}
html += '</div></body></html>\n';
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, html);
if (missing.size)
	console.error('no English for: ' + [...missing].join(', '));
console.log(out);
