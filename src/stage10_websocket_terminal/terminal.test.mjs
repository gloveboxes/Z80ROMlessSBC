import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';
import { gunzipSync } from 'node:zlib';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const html = readFileSync(new URL('./Terminal/index.html', import.meta.url), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1]
  .replace('        initialize,', '        state, elements, setupTerminalEventHandlers, setupKeypad, setupRebootButton, setupWebSocketEventHandlers, getWebSocketUrl, handleProtocolFrame, resetProtocol, closeConnection, scheduleReconnect, initialize,');

function frame(type, sequence, payload = []) {
  const bytes = new Uint8Array(5 + payload.length);
  bytes[0] = type;
  new DataView(bytes.buffer).setUint32(1, sequence, true);
  bytes.set(payload, 5);
  return bytes;
}

function terminal(location = { hostname: '192.0.2.1', port: '', search: '' }) {
  const sent = [];
  let keydown;
  let onData;
  const writeCallbacks = [];
  let deferWrite = false;
  const written = [];
  const timers = new Map();
  const microtasks = [];
  let nextTimer = 1;
  const errors = [];
  const term = {
    focus() {},
    onData(handler) { onData = handler; return { dispose() {} }; },
    onBell() { return { dispose() {} }; },
    attachCustomKeyEventHandler(handler) { keydown = handler; },
    write(data, callback) {
      written.push([...data]);
      if (deferWrite) writeCallbacks.push(callback);
      else callback();
    },
  };
  const context = vm.createContext({
    navigator: { onLine: true }, TextDecoder, TextEncoder, Uint8Array, DataView,
    WebSocket: { OPEN: 1 }, console, URLSearchParams,
    document: { getElementById() { return null; } },
    setTimeout(callback) { const id = nextTimer++; timers.set(id, callback); return id; },
    clearTimeout(id) { timers.delete(id); },
    queueMicrotask(callback) { microtasks.push(callback); },
    window: { location, confirm() { return true; } },
    localStorage: {
      data: new Map(),
      getItem(key) { return this.data.has(key) ? this.data.get(key) : null; },
      setItem(key, value) { this.data.set(key, String(value)); },
    },
  });
  vm.runInContext(script + ';globalThis.api = AltairTerminal;', context);
  const api = context.api;
  api.state.connected = true;
  api.state.ws = { readyState: 1, send(data) { sent.push([...data]); } };
  api.state.term = term;
  api.elements.error = { textContent: '' };
  api.setupTerminalEventHandlers();
  // Use the actual error display, capturing its console notification.
  context.console = { ...console, error(...args) { errors.push(args.join(' ')); } };
  const receive = bytes => api.handleProtocolFrame(bytes.buffer, api.state.ws);
  receive(frame(5, 6));
  sent.length = 0;
  return {
    api, context, sent, written, errors, timers, receive, type: data => onData(data),
    acknowledge() { receive(frame(4, api.state.inputSequence)); },
    deferOutput() { deferWrite = true; },
    finishOutput() { writeCallbacks.shift()(); },
    // Runs what the browser would run when the current task ends.
    endTask() { while (microtasks.length) microtasks.shift()(); },
    press(key, keyCode, modifiers = {}) {
      return keydown({ type: 'keydown', key, keyCode, ...modifiers });
    },
  };
}

test('CP/M key mappings match the tested USB terminal; Ctrl-M is CR', () => {
  const input = terminal();
  for (const [key, code, expected] of [
    ['ArrowUp', 38, 5], ['ArrowDown', 40, 24], ['ArrowLeft', 37, 19],
    ['ArrowRight', 39, 4], ['Insert', 45, 15], ['Delete', 46, 7],
    ['Backspace', 8, 8], ['PageUp', 33, 18], ['PageDown', 34, 22],
  ]) {
    assert.equal(input.press(key, code), false);
    assert.deepEqual(input.sent.at(-1).slice(5), [expected]);
    input.acknowledge();
  }
  assert.equal(input.press('m', 77, { ctrlKey: true }), false);
  assert.deepEqual(input.sent.at(-1).slice(5), [13]);
  input.acknowledge();
});

test('on-screen keypad sends CP/M cursor codes, repeats while held and never focuses', () => {
  const input = terminal();
  let focused = 0;
  input.api.state.term.focus = () => { ++focused; };
  const handlers = new Map();
  const on = (name, handler) => handlers.set(name, [...(handlers.get(name) || []), handler]);
  const listeners = { get: (name) => (ev) => (handlers.get(name) || []).forEach(h => h(ev)) };
  const button = (key) => ({
    dataset: { key }, disabled: false,
    addEventListener(type, handler) { on(`${key}:${type}`, handler); },
  });
  const keys = [...html.matchAll(/<button[^>]*data-key="([^"]+)"/g)].map(match => button(match[1]));
  assert.deepEqual(keys.map(key => key.dataset.key),
                   ['up', 'left', 'right', 'down', 'ctrlc', 'ctrlo', 'esc', 'space', 'enter']);
  const attrs = {};
  const classes = new Set();
  const pad = {
    hidden: true, style: {}, offsetWidth: 360, offsetHeight: 200,
    classList: { add(c) { classes.add(c); }, remove(c) { classes.delete(c); } },
    addEventListener(type, handler) { on(`pad:${type}`, handler); },
    querySelectorAll: () => keys,
    getBoundingClientRect() { return { left: parseFloat(this.style.left), top: parseFloat(this.style.top) }; },
  };
  input.api.elements.keypad = pad;
  input.api.elements.keypadBtn = { setAttribute(name, value) { attrs[name] = value; } };
  Object.assign(input.context.window, {
    innerWidth: 1180, innerHeight: 820,
    matchMedia: () => ({ matches: true }),
    addEventListener(type, handler) { on(`window:${type}`, handler); },
  });
  input.api.elements.terminal = { getBoundingClientRect: () => ({ right: 900, bottom: 700 }) };
  input.api.setupKeypad();
  assert.equal(pad.hidden, false, 'touch devices default to showing the pad');
  assert.equal(attrs['aria-pressed'], 'true');
  assert.deepEqual([pad.style.left, pad.style.top], ['524px', '484px'],
                   "defaults over the terminal's bottom-right corner");

  // Pressing a key never drags the pad.
  const keyTarget = { closest: () => keys[0] };
  listeners.get('pad:pointerdown')({ pointerId: 6, clientX: 530, clientY: 490, target: keyTarget, preventDefault() {} });
  listeners.get('pad:pointermove')({ pointerId: 6, clientX: 106, clientY: 96 });
  assert.deepEqual([pad.style.left, pad.style.top], ['524px', '484px']);
  listeners.get('pad:pointerup')({ pointerId: 6 });

  // Dragging any non-key part of the panel moves it, clamps it on-screen and remembers it.
  const panelTarget = { closest: () => null };
  listeners.get('pad:pointerdown')({ pointerId: 7, clientX: 530, clientY: 490, target: panelTarget, preventDefault() {} });
  listeners.get('pad:pointermove')({ pointerId: 7, clientX: 106, clientY: 96 });
  assert.deepEqual([pad.style.left, pad.style.top], ['100px', '90px']);
  listeners.get('pad:pointermove')({ pointerId: 7, clientX: -500, clientY: 5000 });
  assert.deepEqual([pad.style.left, pad.style.top], ['0px', '620px']);
  listeners.get('pad:pointerup')({ pointerId: 7 });
  assert.deepEqual(JSON.parse(input.context.localStorage.getItem('altair_keypad_pos')), { x: 0, y: 620 });
  input.context.window.innerHeight = 600;
  listeners.get('window:resize')();
  assert.deepEqual([pad.style.left, pad.style.top], ['0px', '400px'], 'rotation keeps the pad on-screen');

  listeners.get('pad:pointerdown')({ pointerId: 8, target: keyTarget, preventDefault() {} });
  assert.ok(classes.has('active'), 'opaque while touched');
  listeners.get('pad:pointerup')({ pointerId: 8 });
  assert.ok(!classes.has('active'));

  const press = (key) => listeners.get(`${key}:pointerdown`)({ preventDefault() {} });
  for (const [key, expected] of [['up', 5], ['left', 19], ['right', 4], ['down', 24],
                                 ['esc', 27], ['ctrlc', 3], ['ctrlo', 15], ['space', 32], ['enter', 13]]) {
    press(key);
    assert.deepEqual(input.sent.at(-1).slice(5), [expected]);
    input.acknowledge();
    listeners.get(`${key}:pointerup`)();
  }

  // Holding a key repeats it until release; the repeat timer is the only timer.
  press('right');
  input.acknowledge();
  const [repeatId] = input.timers.keys();
  const fire = input.timers.get(repeatId);
  input.timers.delete(repeatId);
  fire();
  assert.deepEqual(input.sent.at(-1).slice(5), [4]);
  input.acknowledge();
  listeners.get('right:pointerup')();
  assert.equal(input.timers.size, 0);
  assert.equal(focused, 0, 'keypad must not raise the tablet keyboard');

  input.api.elements.keypadBtn.onclick();
  assert.equal(input.api.elements.keypad.hidden, true);
  assert.equal(input.context.localStorage.getItem('altair_keypad'), 'off');
});

test('xterm input forwards bytes, CP/M controls and pastes; disconnected input is suppressed', () => {
  const input = terminal();
  assert.equal(input.press('c', 67, { ctrlKey: true }), true);
  input.type('\x03\x1aDIR\r');
  assert.deepEqual(input.sent.at(-1), [2, 1, 0, 0, 0, 3, 26, 68, 73, 82, 13]);
  assert.equal(input.api.getWebSocketUrl(), 'ws://192.0.2.1/');
  input.api.state.connected = false;
  const count = input.sent.length;
  input.type('not sent');
  assert.equal(input.sent.length, count);
});

test('Pico HTTP and WebSocket use default port 80 and root, including separately hosted pages', () => {
  const header = readFileSync(new URL('./web_terminal.h', import.meta.url), 'utf8');
  assert.match(header, /Z80_WEB_TERMINAL_PORT\s*=\s*80,/);
  for (const port of ['', '80', '8080', '5500']) {
    const input = terminal({ hostname: '192.0.2.1', port, search: '' });
    assert.equal(input.api.getWebSocketUrl(), 'ws://192.0.2.1/');
  }
  const remote = terminal({
    hostname: 'localhost', port: '5500', search: '?altair=192.0.2.50',
  });
  assert.equal(remote.api.getWebSocketUrl(), 'ws://192.0.2.50/');
  const local = terminal({ hostname: '', port: '', search: '' });
  assert.equal(local.api.getWebSocketUrl(), 'ws://localhost/');
});

test('HTTPS proxies and Dev Tunnels retain default TLS WebSocket URLs', () => {
  const proxy = terminal({
    hostname: 'terminal.example', protocol: 'https:', port: '', search: '',
  });
  assert.equal(proxy.api.getWebSocketUrl(), 'wss://terminal.example/');
  const tunnel = terminal({
    hostname: 'example-80.devtunnels.ms', protocol: 'https:', port: '',
    search: '?altair=192.0.2.50',
  });
  assert.equal(tunnel.api.getWebSocketUrl(), 'wss://example-80.devtunnels.ms/');
});

test('URL construction failures report an error and fall back to default-port localhost', () => {
  const input = terminal();
  input.context.URLSearchParams = class {
    constructor() { throw new Error('URL parameters unavailable'); }
  };
  assert.equal(input.api.getWebSocketUrl(), 'ws://localhost/');
  assert.ok(input.errors.some(error => error.includes('Failed to construct WebSocket URL')));
});

test('ESP32 terminal layout keeps 80 columns and a separate scrollbar strip', () => {
  assert.match(html, /XTERM_COLS:\s*80,/);
  assert.match(html, /XTERM_ROWS:\s*30,/);
  const container = html.match(/#terminal\s*\{([^}]+)\}/)[1];
  assert.match(container, /max-width:\s*calc\(100vw - 40px\)/);
  assert.match(container, /padding:\s*0 12px 0 0/);
  assert.match(container, /overflow:\s*auto/);
  const scrollbar = html.match(/#terminal \.xterm \.xterm-scrollable-element > \.scrollbar\.vertical\s*\{([^}]+)\}/)[1];
  assert.match(scrollbar, /right:\s*-12px !important/);
  assert.match(scrollbar, /width:\s*10px !important/);
  assert.match(html, /<button id="keypadBtn"[^>]*>Keys<\/button>/);
  assert.doesNotMatch(html, /id="(sendCtrlCBtn|sendEscBtn|monitorBtn)"/);
  const keypad = html.slice(html.indexOf('<div id="keypad"'));
  assert.match(keypad, /<button[^>]*data-key="ctrlc">Ctrl\+C<\/button>/);
  assert.match(keypad, /<button[^>]*data-key="ctrlo">Ctrl\+O<\/button>/);
  assert.doesNotMatch(keypad, /data-key="tab"/);
  assert.match(html, /id="terminal_error" role="alert"/);
});

test('1024-byte paste sends one frame per acknowledgement and never resends', () => {
  const input = terminal();
  const paste = Array.from({ length: 1024 }, (_, i) => i & 127);
  input.type(Uint8Array.from(paste));
  assert.equal(input.sent.length, 1);
  assert.equal(input.sent[0].length, 69);
  // TCP delivers the frame; no timer exists to send it again.
  assert.equal(input.timers.size, 0);
  input.type('more');
  assert.equal(input.sent.length, 1);
  const delivered = [];
  for (let i = 0; i < 17; ++i) {
    assert.equal(input.sent.length, i + 1);
    const next = input.sent.at(-1);
    assert.equal(new DataView(Uint8Array.from(next).buffer).getUint32(1, true), i + 1);
    delivered.push(...next.slice(5));
    input.acknowledge();
  }
  assert.deepEqual(delivered, [...paste, 109, 111, 114, 101]);
  assert.equal(input.sent.length, 17);
  assert.equal(input.api.state.inputBuffer.length, 0);
  assert.equal(input.api.state.inputSequence, 18);
  assert.equal(input.timers.size, 0);
});

test('an acknowledgement for anything but the frame in flight is a protocol error', () => {
  const idle = terminal();
  assert.throws(() => idle.receive(frame(4, 1)), /Unexpected terminal input acknowledgement/);
  const input = terminal();
  input.type('A');
  assert.throws(() => input.receive(frame(4, 99)), /Unexpected terminal input acknowledgement/);
  input.acknowledge();
  assert.throws(() => input.receive(frame(4, 1)), /Unexpected terminal input acknowledgement/);
});

test('output is ACKed only after xterm consumes it; a repeated frame is a protocol error', () => {
  const input = terminal();
  input.deferOutput();
  const output = frame(1, 1, [27, 91, 72, 65]);
  input.receive(output);
  input.endTask();
  assert.deepEqual(input.written, [[27, 91, 72, 65]]);
  assert.equal(input.sent.length, 0);
  input.finishOutput();
  assert.equal(input.sent.length, 0);
  input.endTask();
  assert.deepEqual(input.sent, [[3, 1, 0, 0, 0]]);
  input.endTask();
  assert.equal(input.sent.length, 1);
  assert.throws(() => input.receive(output), /Out-of-order/);
  assert.throws(() => input.receive(frame(1, 4, [66])), /Out-of-order/);
  assert.equal(input.written.length, 1);
});

test('input limit rejects the whole new paste and reconnect never replays pending input', () => {
  const input = terminal();
  input.type('X'.repeat(65536));
  assert.equal(input.api.state.inputBuffer.length, 65536);
  input.type('rejected');
  assert.equal(input.api.state.inputBuffer.length, 65536);
  assert.ok(input.errors.some(error => error.includes('queue full')));
  assert.match(input.api.elements.error.textContent, /queue full/);
  input.api.resetProtocol(true);
  assert.ok(input.errors.some(error => error.includes('unconfirmed')));
  assert.match(input.api.elements.error.textContent, /unconfirmed/);
  assert.equal(input.api.state.inputBuffer.length, 0);
  assert.equal(input.timers.size, 0);
  input.type('not ready');
  assert.equal(input.api.state.inputBuffer.length, 0);
  input.receive(frame(5, 6));
  input.type('N');
  assert.deepEqual(input.sent.at(-1), [2, 1, 0, 0, 0, 78]);
});

test('an old xterm callback cannot acknowledge bytes on a replacement connection', () => {
  const input = terminal();
  input.deferOutput();
  input.receive(frame(1, 1, [65]));
  input.api.resetProtocol();
  input.api.state.ws = { readyState: 1, send(data) { input.sent.push([...data]); } };
  input.receive(frame(5, 6));
  const count = input.sent.length;
  input.finishOutput();
  input.endTask();
  assert.equal(input.sent.length, count);
  assert.equal(input.api.state.outputSequence, 1);
});

test('an ACK queued before a reset is not sent on the new session', () => {
  const input = terminal();
  input.receive(frame(1, 1, [65]));
  input.api.resetProtocol();
  input.receive(frame(5, 6));
  const count = input.sent.length;
  input.endTask();
  assert.equal(input.sent.length, count);
  input.receive(frame(1, 1, [66]));
  input.endTask();
  assert.deepEqual(input.sent.at(-1), [3, 1, 0, 0, 0]);
  assert.equal(input.sent.length, count + 1);
});

test('protocol readiness is required and sequence counters wrap at uint32', () => {
  const input = terminal();
  input.api.state.protocolReady = false;
  input.type('A');
  assert.equal(input.sent.length, 0);
  assert.match(input.api.elements.error.textContent, /handshake/);
  input.receive(frame(5, 6));
  assert.deepEqual(input.sent.shift(), [6, 6, 0, 0, 0]);

  input.api.state.inputSequence = 0xffffffff;
  input.type('AB'.repeat(64));
  assert.deepEqual(input.sent[0].slice(1, 5), [255, 255, 255, 255]);
  input.receive(frame(4, 0xffffffff));
  assert.deepEqual(input.sent[1].slice(1, 5), [0, 0, 0, 0]);
  input.receive(frame(4, 0));
  assert.equal(input.api.state.inputBuffer.length, 0);
  assert.equal(input.timers.size, 0);

  input.sent.length = 0;
  input.api.state.outputSequence = 0xffffffff;
  input.api.state.outputConsumed = 0xfffffffe;
  input.api.state.outputAcked = 0xfffffffe;
  input.receive(frame(1, 0xffffffff, [65]));
  input.endTask();
  input.receive(frame(1, 0, [66]));
  input.endTask();
  assert.deepEqual(input.written, [[65], [66]]);
  assert.deepEqual(input.sent, [[3, 255, 255, 255, 255], [3, 0, 0, 0, 0]]);
  assert.equal(input.api.state.outputSequence, 1);
});

test('a full window enters xterm before any ACK; frames parsed in one task share one cumulative ACK', () => {
  const input = terminal();
  input.deferOutput();
  for (let sequence = 1; sequence <= 8; ++sequence) {
    const payload = Array(1024).fill(64 + sequence);
    input.receive(frame(1, sequence, payload));
    assert.deepEqual(input.written[sequence - 1], payload);
  }
  input.endTask();
  assert.equal(input.written.length, 8);
  assert.equal(input.sent.length, 0);
  assert.equal(input.api.state.outputPending, 8);
  assert.throws(() => input.receive(frame(1, 9, [73])), /window exceeded/);
  // xterm parses two frames, yields, then parses the other six.
  input.finishOutput();
  input.finishOutput();
  assert.equal(input.sent.length, 0);
  input.endTask();
  assert.deepEqual(input.sent, [[3, 2, 0, 0, 0]]);
  for (let i = 0; i < 6; ++i) input.finishOutput();
  input.endTask();
  assert.deepEqual(input.sent, [[3, 2, 0, 0, 0], [3, 8, 0, 0, 0]]);
  assert.equal(input.api.state.outputPending, 0);
  // A whole window consumed in one task costs one ACK frame, not eight.
  for (let sequence = 9; sequence <= 16; ++sequence) input.receive(frame(1, sequence, [70]));
  for (let i = 0; i < 8; ++i) input.finishOutput();
  input.endTask();
  assert.deepEqual(input.sent.at(-1), [3, 16, 0, 0, 0]);
  assert.equal(input.sent.length, 3);
});

test('1024-byte output limit agrees with firmware and rejects oversized or empty payloads', () => {
  const header = readFileSync(new URL('./web_terminal.h', import.meta.url), 'utf8');
  assert.match(header, /Z80_WEB_TERMINAL_FRAME_BYTES\s*=\s*1024,/);
  assert.match(header, /Z80_WEB_TERMINAL_OUTPUT_WINDOW\s*=\s*8,/);
  assert.match(html, /OUTPUT_FRAME_BYTES:\s*1024,/);
  assert.match(html, /OUTPUT_WINDOW:\s*8,/);
  const input = terminal();
  input.receive(frame(1, 1, Array(1024).fill(65)));
  assert.equal(input.written[0].length, 1024);
  assert.throws(() => input.receive(frame(1, 2, Array(1025).fill(66))), /Unsupported/);
  assert.throws(() => input.receive(frame(1, 2)), /Unsupported/);
  assert.equal(input.written.length, 1);
});

test('LZ4 output decodes overlapping matches and is acknowledged after xterm consumption', () => {
  const input = terminal();
  input.deferOutput();
  // LZ4 block for 1024 copies of A, generated by the reference compressor.
  const block = [0, 4, 31, 65, 1, 0, 255, 255, 255, 234, 80, 65, 65, 65, 65, 65];
  input.receive(frame(9, 1, block));
  input.receive(frame(1, 2, [66]));
  assert.deepEqual(input.written, [Array(1024).fill(65), [66]]);
  input.endTask();
  assert.equal(input.sent.length, 0);
  input.finishOutput();
  input.finishOutput();
  input.endTask();
  assert.deepEqual(input.sent, [[3, 2, 0, 0, 0]]);

  // The last match starts exactly 12 bytes before the block ends,
  // followed by the required five literal bytes.
  const boundary = [0, 1, 31, 65, 1, 0, 224, 3, 1, 0, 80, 65, 65, 65, 65, 65];
  input.receive(frame(9, 3, boundary));
  assert.deepEqual(input.written.at(-1), Array(256).fill(65));
  input.finishOutput();
  input.endTask();
  assert.deepEqual(input.sent.at(-1), [3, 3, 0, 0, 0]);
});

test('invalid LZ4 blocks fail before queuing output or advancing the sequence', () => {
  const input = terminal();
  for (const payload of [
    [0, 5, 0], // Excessive decoded length.
    [0, 4, 31, 65, 0, 0, 255, 234], // Zero offset.
    [0, 4, 31, 65, 2, 0, 255, 234], // Offset beyond prior output.
    [0, 4, 31, 65, 1, 0, 255], // Truncated match length.
    [0, 4, 31, 65, 1, 0, 255, 255, 255, 255, 255, 1], // Excessive match.
    [0, 4, 80, 65, 65, 65, 65, 65], // Wrong decoded length.
    [0, 1, 31, 65, 1, 0, 235, 16, 65], // Only one final literal.
    [0, 1, 31, 65, 1, 0, 225, 2, 1, 0, 80, 65, 65, 65, 65, 65], // Final match begins 11 bytes before end.
  ]) {
    assert.throws(() => input.receive(frame(9, 1, payload)), /Invalid compressed/);
    assert.equal(input.api.state.outputSequence, 1);
    assert.equal(input.written.length, 0);
  }
});

test('protocol reset invalidates callbacks even if the socket object is unchanged', () => {
  const input = terminal();
  input.deferOutput();
  input.receive(frame(1, 1, [65]));
  input.api.resetProtocol();
  input.receive(frame(5, 6));
  const count = input.sent.length;
  input.finishOutput();
  input.endTask();
  assert.equal(input.sent.length, count);
  assert.equal(input.api.state.outputPending, 0);
  assert.equal(input.api.state.outputSequence, 1);
});

test('unsupported protocol versions are rejected and reconnect attempts really stop at five', () => {
  const input = terminal();
  for (const version of [1, 2, 3, 4, 5, 7]) {
    assert.throws(() => input.receive(frame(5, version)), /Unsupported/);
  }
  input.api.state.connected = false;
  for (let attempt = 0; attempt < 7; ++attempt) {
    input.api.state.reconnectTimer = null;
    input.api.scheduleReconnect();
  }
  assert.equal(input.api.state.reconnectAttempts, 5);
  assert.equal(input.timers.size, 5);
});

test('embedded gzip is deterministic and decompresses to the exact copied terminal page', () => {
  const temporary = mkdtempSync(join(tmpdir(), 'z80-terminal-'));
  try {
    const output = join(temporary, 'static_html_hex.h');
    const tool = fileURLToPath(new URL('./embed_html.py', import.meta.url));
    const source = fileURLToPath(new URL('./Terminal/index.html', import.meta.url));
    const run = () => {
      const result = spawnSync('python3', [tool, source, output], { encoding: 'utf8' });
      assert.equal(result.status, 0, result.stderr);
      return readFileSync(output, 'utf8');
    };
    const header = run();
    assert.equal(header, run());
    const bytes = Buffer.from([...header.matchAll(/0x([0-9a-f]{2})/g)]
      .map(match => parseInt(match[1], 16)));
    assert.equal(gunzipSync(bytes).toString('utf8'), html);
    assert.match(header, new RegExp(`static_html_gz_len = ${bytes.length}u`));
  } finally {
    rmSync(temporary, { recursive: true });
  }
});


test('reboot bypasses terminal input, requires confirmation, and suppresses duplicate clicks', () => {
  const input = terminal();
  input.api.elements.rebootBtn = {};
  input.api.elements.rebootStatus = { textContent: '' };
  input.api.setupRebootButton();
  input.context.window.confirm = () => false;
  input.api.elements.rebootBtn.onclick();
  assert.equal(input.sent.length, 0);
  input.context.window.confirm = () => true;
  input.type('busy'); // Leave ordinary input unacknowledged.
  input.sent.length = 0;
  input.api.elements.rebootBtn.onclick();
  assert.deepEqual(input.sent, [[7, 0, 0, 0, 0]]);
  assert.equal(input.api.elements.rebootBtn.disabled, true);
  input.api.elements.rebootBtn.onclick();
  input.type('ignored');
  assert.equal(input.sent.length, 1);
  input.receive(frame(8, 2));
  assert.match(input.api.elements.rebootStatus.textContent, /Flushing/);
  input.receive(frame(8, 3));
  assert.equal(input.api.elements.rebootStatus.textContent, 'Flushing disks -> Restarting...');
  input.receive(frame(8, 3));
  assert.equal(input.api.elements.rebootStatus.textContent, 'Flushing disks -> Restarting...');
  input.receive(frame(8, 7)); // A pre-reboot ready report cannot complete this request.
  assert.equal(input.api.state.rebootPending, true);
  input.api.state.rebootDisconnected = true;
  input.api.resetProtocol();
  input.receive(frame(5, 6));
  assert.equal(input.api.state.rebootPending, false);
  assert.equal(input.api.elements.rebootStatus.textContent, '');
  input.receive(frame(8, 7));
  assert.equal(input.api.state.rebootPending, false);
  assert.equal(input.api.elements.rebootBtn.disabled, false);
  assert.equal(input.api.elements.rebootStatus.textContent, '');
  assert.equal(input.api.state.rebootTimer, null);
});

test('reboot reports storage failure, timeout and rejection without forcing reset', () => {
  for (const [status, message] of [[4, /storage error/], [5, /timed out/], [6, /rejected/]]) {
    const input = terminal();
    input.api.elements.rebootBtn = {};
    input.api.elements.rebootStatus = { textContent: '' };
    input.api.setupRebootButton();
    input.api.elements.rebootBtn.onclick();
    input.receive(frame(8, status));
    assert.equal(input.api.state.rebootPending, false);
    assert.match(input.api.elements.rebootStatus.textContent, message);
    assert.equal(input.api.state.rebootTimer, null);
    assert.equal(input.sent.filter(f => f[0] === 7).length, 1);
  }
});


test('only a requested reboot automatically reconnects after socket closure', () => {
  for (const reboot of [false, true]) {
    const input = terminal();
    input.api.elements.rebootBtn = {};
    input.api.elements.rebootStatus = { textContent: '' };
    input.api.setupRebootButton();
    input.api.setupWebSocketEventHandlers('192.0.2.1');
    if (reboot) input.api.elements.rebootBtn.onclick();
    input.api.state.ws.onclose({ code: 1006, reason: '' });
    if (reboot) {
      assert.equal(input.api.elements.rebootStatus.textContent, 'Reconnecting...');
    }
    assert.equal(input.api.state.rebootDisconnected, reboot);
    assert.equal(input.api.state.reconnectTimer !== null, reboot);
    assert.equal(input.api.state.connected, false);
    assert.equal(input.api.elements.rebootBtn.disabled, true);
  }
});

test('an unconfirmed reboot times out without resending the request', () => {
  const input = terminal();
  input.api.elements.rebootBtn = {};
  input.api.elements.rebootStatus = { textContent: '' };
  input.api.setupRebootButton();
  input.api.elements.rebootBtn.onclick();
  const callback = input.timers.get(input.api.state.rebootTimer);
  callback();
  assert.equal(input.api.state.rebootPending, false);
  assert.match(input.api.elements.rebootStatus.textContent, /not confirmed/);
  assert.equal(input.sent.filter(f => f[0] === 7).length, 1);
});


test('reconnect clears reboot progress without claiming the reboot was confirmed', () => {
  const input = terminal();
  input.api.elements.rebootBtn = {};
  input.api.elements.rebootStatus = { textContent: '' };
  input.api.setupRebootButton();
  input.api.elements.rebootBtn.onclick();
  input.api.state.rebootDisconnected = true;
  input.api.resetProtocol();
  input.receive(frame(5, 6));
  input.receive(frame(8, 7));
  assert.equal(input.api.elements.rebootStatus.textContent, '');
});


test('a reopened browser watches a pending request without claiming disks are flushing', () => {
  const input = terminal();
  input.api.elements.rebootBtn = {};
  input.api.elements.rebootStatus = { textContent: '' };
  input.api.setupRebootButton();
  input.receive(frame(8, 1));
  assert.match(input.api.elements.rebootStatus.textContent, /Waiting for Pico supervisor/);
  assert.doesNotMatch(input.api.elements.rebootStatus.textContent, /Flushing/);
  const timer = input.api.state.rebootTimer;
  assert.notEqual(timer, null);
  input.receive(frame(8, 2));
  assert.equal(input.api.state.rebootTimer, timer);
  input.timers.get(timer)();
  assert.equal(input.api.state.rebootPending, false);
  assert.equal(input.api.elements.rebootBtn.disabled, true);
  assert.match(input.api.elements.rebootStatus.textContent, /not confirmed/);
  input.api.elements.rebootBtn.onclick();
  assert.equal(input.sent.filter(f => f[0] === 7).length, 0);
});

test('a server timeout survives reconnect and blocks repeated reboot requests', () => {
  const input = terminal();
  input.api.elements.rebootBtn = {};
  input.api.elements.rebootStatus = { textContent: '' };
  input.api.setupRebootButton();
  input.receive(frame(8, 5));
  assert.equal(input.api.elements.rebootBtn.disabled, true);
  input.api.elements.rebootBtn.onclick();
  assert.equal(input.sent.filter(f => f[0] === 7).length, 0);
  input.api.resetProtocol();
  input.receive(frame(5, 6));
  input.receive(frame(8, 5));
  assert.match(input.api.elements.rebootStatus.textContent, /timed out/);
  assert.equal(input.api.elements.rebootBtn.disabled, true);
});
