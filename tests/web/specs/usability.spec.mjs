// Fixes of the usability study of 2026-10-30 (resolve-hil results/usability/2026-10-30/report.md; RESOLVE.md
// "Usability fixes"): the first connection (B1), unplug/replug (M3), a graph made before its ID is on the bus (M4),
// modal dialogs that fit the page and stay in front (M5, owner 2026-11-01), the right panel and logging (M7), Save Log
// File (M8), right-click graphs without a DBC (M9), Frame Search results (M6), the status bar (m1), Interpret Frames
// after a reload (m3). The tab bar's findings (M1, M2, M10, M11) are in tabs.spec. Clicks are real mouse clicks where
// the finding is about clicking or layout; results are read through the test hook. Pictures: results/usability/.
import { join } from 'node:path';
import { mkdirSync, readFileSync } from 'node:fs';
import { test, expect, fake, RESULTS, settle } from '../lib/harness.mjs';

const DIR = join(RESULTS, 'usability');
mkdirSync(DIR, { recursive: true });
const shot = (page, name) => page.screenshot({ path: join(DIR, `${name}.png`) });
const hook = (page, fn, ...args) => page.evaluate(([f, a]) => window.webSavvyCAN[f](...a), [fn, args]);
const conn = (page) => hook(page, 'connectionState');
/** A real mouse click on a widget of the open modal dialog (`role`, `name`, as the accessibility tree names it): the
 * keyboard goes to it, as when a user clicks into a dialog. */
async function clickIn(page, role, name) {
  const el = page.getByRole(role, name ? { name } : {}).last();
  const b = await el.boundingBox();
  await page.mouse.click(b.x + Math.min(20, b.width / 2), b.y + b.height / 2);
  await page.waitForTimeout(250);
}
const statusText = async (page) => (await hook(page, 'statusBar')).map((l) => l.text).join(' | ');

/** Connection > Open Connection Window > Add New Device Connection > GVRET, the bus in the dialog, Create. */
async function createGvret(app, page, { bitrate = 500000, fd = true, dataBitrate = 2000000, picture } = {}) {
  await app.menu('Connection', 'Open Connection Window');
  await app.click('button', 'Add New Device Connection');
  await app.click('radio', 'Serial Connection (GVRET)');
  const fdBox = await app.need(app.role('checkbox', /^CAN-FD$/), 'checkbox "CAN-FD" in the GVRET New Connection dialog');
  await app.pickCombo(fdBox, 'Shift+Tab', bitrate);
  await app.setChecked(fdBox, fd);
  if (fd) await app.pickCombo(fdBox, 'Tab', dataBitrate);
  const granted = await page.evaluate(async () => (await navigator.serial.getPorts()).length > 0);
  if (!granted) await app.chooseDevice();
  await page.waitForFunction(() => window.resolveWebSerial && window.resolveWebSerial.ports().length > 0, null, { timeout: 15000 });
  if (picture) await shot(page, picture);
  await app.click('button', 'Create New Connection');
}

test.describe('B1: the first connection', () => {
  test('GVRET: Create New Connection enables the bus as chosen; frames flow without Bus Details; Bus Details tell the truth', async ({ app, page }) => {
    test.setTimeout(120_000);
    await app.open();
    await createGvret(app, page, { bitrate: 500000, fd: true, dataBitrate: 2000000, picture: 'b1-new-connection-gvret' });
    // before the device has answered: no made-up "Speed 33333"
    const early = await conn(page);
    expect(early.bus.speed, 'Bus Details before the device answered: not SavvyCAN\'s first list entry').not.toBe('33333');
    // rc1's bus opens by itself, as chosen
    await page.waitForFunction(() => window.__rc1.stats().channel.open, null, { timeout: 15000 });
    const ch = (await fake.stats(page)).channel;
    expect(ch, 'rc1 set up as chosen in the dialog').toMatchObject({ open: true, bitrate: 500000, fdMode: true, dataBitrate: 2000000 });
    await expect.poll(async () => (await conn(page)).bus, { timeout: 10000 }).toMatchObject({
      enabled: true, speed: '500000', enableBus: true, canFd: true, dataRate: '2000000', title: 'Bus Details:' });
    const st = await conn(page);
    expect(st.rows[0][2], 'the port by its name').toBe('resolve-can-1');
    await shot(page, 'b1-after-create');
    await app.closeConnectionWindow();
    await fake.setTraffic(page, 'leaf', { seconds: 2 });
    await page.waitForTimeout(2500);
    const [s, a] = await settle(page);
    expect(a.framesReceived, 'every frame, without Enable Bus + Save Bus Settings').toBe(s.encoded);
    expect(s.encoded).toBeGreaterThan(500);
    expect(await statusText(page)).toMatch(/Connected to 1 bus\b/);
    await shot(page, 'b1-frames');
  });

  test('GVRET classic 250k from the dialog; Bus Details + Save Bus Settings still work (SavvyCAN\'s way)', async ({ app, page }) => {
    test.setTimeout(120_000);
    await app.open();
    await createGvret(app, page, { bitrate: 250000, fd: false });
    await page.waitForFunction(() => window.__rc1.stats().channel.open, null, { timeout: 15000 });
    expect((await fake.stats(page)).channel).toMatchObject({ bitrate: 250000, fdMode: false });
  });

  test('SavvyCAN\'s Bus Details + Save Bus Settings still set the bus', async ({ app, page }) => {
    test.setTimeout(120_000);
    await app.open();
    await app.connect({ protocol: 'gvret', fd: false, bitrate: 1000000, busDetails: true });
    await expect.poll(async () => (await fake.stats(page)).channel, { timeout: 10000 }).toMatchObject({ open: true, bitrate: 1000000, fdMode: false });
  });
});

test.describe('M3: unplug and replug', () => {
  test.use({ fakeOptions: { serial: { granted: true } } });
  test('unplugged: the status bar says so; plugged back in: connected again by itself, bus enabled, frames flow', async ({ app, page }) => {
    test.setTimeout(120_000);
    await app.open();
    await app.connect({ protocol: 'gvret', fd: true });
    await fake.setTraffic(page, 'leaf', { seconds: 1 });
    await page.waitForTimeout(1500);
    // no accessibility layer events on unplug (Qt 6.12 bug, README): read through the hook only
    await page.evaluate(() => window.__rc1.unplug());
    await expect.poll(() => statusText(page), { timeout: 5000 }).toMatch(/resolve-can-1 unplugged/);
    await shot(page, 'm3-unplugged');
    const before = (await fake.appStats(page)).framesReceived;
    await page.evaluate(() => window.__rc1.replug());
    await page.waitForFunction(() => window.__rc1.stats().channel.open, null, { timeout: 15000 });
    expect((await fake.stats(page)).channel, 'the bus as it was').toMatchObject({ bitrate: 500000, fdMode: true });
    await expect.poll(() => statusText(page), { timeout: 5000 }).toMatch(/Connected to 1 bus\b/);
    await fake.setTraffic(page, 'leaf', { seconds: 1 });
    await page.waitForTimeout(1500);
    const [s, a] = await settle(page);
    expect(a.framesReceived - before, 'frames again, no clicks').toBe(s.encoded);
    await shot(page, 'm3-replugged');
  });

  test('Reset Selected Device: the row stays selected, Bus Details re-read, the bus enabled again', async ({ app, page }) => {
    test.setTimeout(120_000);
    await app.open();
    await app.connect({ protocol: 'gvret', fd: false });
    await app.menu('Connection', 'Open Connection Window');
    await app.click('button', 'Reset Selected Device');
    await page.waitForTimeout(500);
    expect((await conn(page)).selectedRow, 'the row stays selected').toBe(0);
    await page.waitForFunction(() => window.__rc1.stats().channel.open, null, { timeout: 15000 });
    await expect.poll(async () => (await conn(page)).bus, { timeout: 10000 }).toMatchObject({ enabled: true, enableBus: true, speed: '500000' });
    await app.closeConnectionWindow();
    await fake.setTraffic(page, 'leaf', { seconds: 1 });
    await page.waitForTimeout(1500);
    const [s, a] = await settle(page);
    expect(a.framesReceived).toBe(s.encoded);
  });
});

test('M4: a graph made before its ID is on the bus shows the data, not an 8 µs window; Reset View from the first point', async ({ app, page }) => {
  test.setTimeout(120_000);
  await app.open();
  await app.connect({ protocol: 'gvret', fd: false });
  await hook(page, 'addGraph', 0x1da, 0, 8, true);
  await page.waitForTimeout(500);
  await fake.setTraffic(page, 'leaf', { seconds: 4 });
  await page.waitForTimeout(4500);
  const g = await hook(page, 'graphState');
  const span = g.series[0].lastKey - g.series[0].firstKey;
  expect(span, 'the data spans seconds').toBeGreaterThan(2e6);
  expect(g.xUpper - g.xLower, 'the view: at least a second of the data while following').toBeGreaterThanOrEqual(1e6 - 1);
  expect(g.xUpper, 'following the newest point').toBeCloseTo(g.series[0].lastKey, 0);
  await shot(page, 'm4-graph-before-traffic');
  // the graph window has no menu bar in the browser (owner 2026-11-01): Reset View from the plot's right-click menu
  await page.mouse.click(640, 420, { button: 'right' });
  await page.waitForTimeout(400);
  await page.getByRole('menuitem', { name: /^Reset View/ }).last().click({ force: true });
  await page.waitForTimeout(400);
  const r = await hook(page, 'graphState');
  expect(r.xLower, 'Reset View starts at the first point').toBe(r.series[0].firstKey);
});

// ---- modal dialogs: in front until closed, never lost (owner 2026-11-01), within the page (M5)
async function openAddNewGraph(app, page) {
  await hook(page, 'addGraph', 0x1da, 0, 8, true);
  await page.waitForTimeout(500);
  await hook(page, 'openGraphDialog');
  await page.waitForFunction(() => window.webSavvyCAN.graphDialog().open, null, { timeout: 10000 });
  await page.waitForTimeout(500);
}
/** The dialog's own pixels are still on top: the area inside its frame looks as before. */
async function sameArea(page, before, box) {
  const after = await page.screenshot({ clip: box });
  return page.evaluate(async ([a64, b64]) => {
    const load = (s) => new Promise((r) => { const i = new Image(); i.onload = () => r(i); i.src = 'data:image/png;base64,' + s; });
    const [ia, ib] = await Promise.all([load(a64), load(b64)]);
    const c = new OffscreenCanvas(ia.width, ia.height), g = c.getContext('2d');
    g.drawImage(ia, 0, 0); const da = g.getImageData(0, 0, ia.width, ia.height).data;
    g.drawImage(ib, 0, 0); const db = g.getImageData(0, 0, ia.width, ia.height).data;
    let n = 0;
    for (let i = 0; i < da.length; i += 16) if (Math.abs(da[i] - db[i]) + Math.abs(da[i + 1] - db[i + 1]) + Math.abs(da[i + 2] - db[i + 2]) > 40) n++;
    return 1 - n / (da.length / 16);
  }, [before.toString('base64'), after.toString('base64')]);
}

for (const theme of ['light', 'dark']) {
  test.describe(`modal dialogs stay in front (${theme})`, () => {
    test.use({ colorScheme: theme });
    test(`${theme}: Add New Graph keeps its place and typed values when the user clicks beside it`, async ({ app, page }) => {
      test.setTimeout(120_000);
      await app.open();
      await app.setTheme(theme);
      await openAddNewGraph(app, page);
      // type into its fields (real keys into the focused Name field, then the ID)
      await page.keyboard.type('my graph');
      await hook(page, 'setGraphDialogField', 'id', 0x55b);
      await hook(page, 'setGraphDialogField', 'startBit', 16);
      const d = await hook(page, 'graphDialog');
      const vp = page.viewportSize();
      const box = { x: Math.max(0, d.x + 4), y: Math.max(0, d.y + 30), width: Math.min(d.width - 8, vp.width - d.x - 8), height: Math.min(d.height - 40, vp.height - d.y - 40) };
      expect(box.width > 50 && box.height > 50, `the dialog on the page: ${JSON.stringify(d)}`).toBe(true);
      const before = await page.screenshot({ clip: box });
      const tabs = await hook(page, 'tabs');
      const clicks = [
        [tabs.tabs[0].x + 20, tabs.tabs[0].y + 10, 'the Frames tab'],
        [tabs.tabs[1].x + 20, tabs.tabs[1].y + 10, 'the graph tab'],
        [1250, 18, 'the top bar\'s right end'],
        [Math.max(5, d.x - 30), 400, 'the page left of the dialog'],
        [Math.min(1275, d.x + d.width + 30), 700, 'the page right of the dialog'],
        [640, 790, 'the status bar'],
      ];
      for (const [x, y, where] of clicks) {
        await page.mouse.click(x, y);
        await page.waitForTimeout(400);
        const m = await hook(page, 'modal');
        expect(m.open && m.class, `after a click on ${where}: still open`).toBe('NewGraphDialog');
        expect(m.stackIndex, `after a click on ${where}: the window in front`).toBe(m.topIndex);
        expect(await sameArea(page, before, box), `after a click on ${where}: its pixels on top`).toBeGreaterThan(0.9);
      }
      const after = await hook(page, 'graphDialog');
      expect(after, 'typed values kept').toMatchObject({ txtName: 'my graph', txtID: '0x55B', txtStartBit: '16' });
      await shot(page, `modal-${theme}-graph-after-clicks`);
      // Enter adds the graph ("Add this graph" is the default button), once the user is back in the dialog
      await clickIn(page, 'textbox');   // a field of the dialog (the keyboard there again)
      await page.keyboard.press('Enter');
      await page.waitForFunction(() => !window.webSavvyCAN.graphDialog().open, null, { timeout: 5000 });
      expect((await hook(page, 'graphState')).graphs, 'Enter added the graph').toBe(2);
    });

    for (const cls of ['NewConnectionDialog', 'AboutDialog']) {
      test(`${theme}: ${cls} stays in front when clicked beside`, async ({ app, page }) => {
        test.setTimeout(120_000);
        await app.open();
        await app.setTheme(theme);
        if (cls === 'NewConnectionDialog') {
          await app.menu('Connection', 'Open Connection Window');
          await app.click('button', 'Add New Device Connection');
        } else await app.menu('Help', 'About');
        await page.waitForFunction(() => window.webSavvyCAN.modal().open, null, { timeout: 10000 });
        await page.waitForTimeout(500);
        const m0 = await hook(page, 'modal');
        expect(m0.class).toBe(cls);
        for (const [x, y] of [[30, 18], [Math.max(5, m0.x - 20), 300], [1250, 760]]) {
          await page.mouse.click(x, y);
          await page.waitForTimeout(400);
          const m = await hook(page, 'modal');
          expect(m.class, `${cls}: still open after a click at ${x},${y}`).toBe(cls);
          expect(m.stackIndex, `${cls}: in front`).toBe(m.topIndex);
        }
        await shot(page, `modal-${theme}-${cls}`);
      });
    }
  });
}

// M5: Graph Settings within the page at the owner's sizes (MacBook Chrome) and at 125 % zoom; buttons always in view
const SIZES = [
  { w: 1440, h: 800, dpr: 2, name: '1440x800@2' },
  { w: 1280, h: 650, dpr: 1, name: '1280x650' },
  { w: 1512, h: 860, dpr: 2, name: '1512x860@2' },
  { w: 1280, h: 800, dpr: 1, name: '1280x800' },
  { w: 1024, h: 640, dpr: 1.25, name: '1024x640-zoom125' },
  { w: 1024, h: 600, dpr: 1, name: '1024x600' },
];
for (const size of SIZES) {
  for (const theme of ['light', 'dark']) {
    test.describe(`M5 Graph Settings ${size.name} ${theme}`, () => {
      test.use({ viewport: { width: size.w, height: size.h }, deviceScaleFactor: size.dpr, colorScheme: theme });
      test(`M5: Graph Settings fits ${size.name} (${theme}), "Add this graph" in view and default`, async ({ app, page }) => {
        test.setTimeout(90_000);
        await app.open();
        await app.setTheme(theme);
        await openAddNewGraph(app, page);
        const d = await hook(page, 'graphDialog');
        await shot(page, `m5-${size.name}-${theme}`);
        expect(d.y, 'its title bar on the page').toBeGreaterThanOrEqual(0);
        expect(d.y + d.height, 'its bottom on the page').toBeLessThanOrEqual(size.h);
        expect(d.x + d.width, 'its right edge on the page').toBeLessThanOrEqual(size.w);
        const b = d.addButton;
        expect(b.visible && b.isDefault, '"Add this graph": shown, the default button').toBe(true);
        expect(b.y + b.height, '"Add this graph" inside the page').toBeLessThanOrEqual(size.h);
        expect(b.y, '"Add this graph" inside the dialog').toBeGreaterThan(d.y);
        // a CAN FD frame: the 64-byte bit grid, the dialog still within the page and its buttons in view
        await hook(page, 'setGraphDialogField', 'frameLen', 64);
        await page.waitForTimeout(400);
        const fd = await hook(page, 'graphDialog');
        await shot(page, `m5-${size.name}-${theme}-fd64`);
        expect(fd.gridBytes, 'the 64-byte grid').toBe(64);
        expect(fd.x >= 0 && fd.y >= 0 && fd.x + fd.width <= size.w && fd.y + fd.height <= size.h, `FD: within the page ${JSON.stringify(fd)}`).toBe(true);
        const fb = fd.addButton;
        expect(fb.x + fb.width <= size.w && fb.y + fb.height <= size.h, 'FD: "Add this graph" in view').toBe(true);
        await hook(page, 'setGraphDialogField', 'frameLen', -1);
        await page.waitForTimeout(300);
        const b2 = (await hook(page, 'graphDialog')).addButton;
        // a real click on it adds the graph
        await hook(page, 'setGraphDialogField', 'id', 0x1db);
        await page.mouse.click(b2.x + b2.width / 2, b2.y + b2.height / 2);
        await page.waitForFunction(() => !window.webSavvyCAN.graphDialog().open, null, { timeout: 5000 });
        expect((await hook(page, 'graphState')).graphs).toBe(2);
      });
    });
  }
}

// ---- M8: File > Save Log File / Save Filtered Log File make a file in the browser
async function captureSave(page, action) {
  await page.evaluate(() => {
    window.__saved = null;
    window.showSaveFilePicker = async (opts) => {
      const parts = [];
      const name = opts?.suggestedName || 'saved';
      return { kind: 'file', name, createWritable: async () => ({
        write: async (chunk) => { parts.push(chunk?.data ?? chunk); },
        close: async () => { window.__saved = { name, text: await new Blob(parts).text() }; },
      }) };
    };
  });
  const download = page.waitForEvent('download', { timeout: 20000 }).catch(() => null);
  await action();
  const picked = page.waitForFunction(() => window.__saved, null, { timeout: 20000 }).then((h) => h.jsonValue()).catch(() => null);
  const downloaded = download.then(async (d) => (d ? { name: d.suggestedFilename(), text: readFileSync(await d.path(), 'utf8') } : null));
  return Promise.race([picked.then((v) => v || downloaded), downloaded.then((v) => v || picked)]);
}
const LOG = Array.from({ length: 300 }, (_, i) => ({ time: 1000000 + i * 1000, id: i % 3 ? 0x1da : 0x55b, data: [i & 255, 1, 2, 3, 4, 5, 6, (i >> 8) & 255] }));

test('M8: Save Log File downloads a GVRET CSV (SavvyCAN_<time>.csv) of the trace; the format list works (candump)', async ({ app, page }) => {
  test.setTimeout(120_000);
  const { writeCsv } = await import('../lib/retools.mjs');
  const { file } = writeCsv('usability-save.csv', LOG);
  await app.open();
  await app.loadFile(file, LOG.length);
  const csv = await captureSave(page, async () => {
    await app.menu('File', /^Save Log File$/i);
    await page.waitForFunction(() => window.webSavvyCAN.modal().open, null, { timeout: 10000 });
    await shot(page, 'm8-format');
    await clickIn(page, 'button', /^OK$/);   // GVRET, the list's first entry
  });
  expect(csv, 'a file came out').toBeTruthy();
  expect(csv.name).toMatch(/^SavvyCAN_\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d\.csv$/);
  const rows = csv.text.trim().split('\n');
  expect(rows[0]).toMatch(/^Time Stamp,ID,Extended/);
  expect(rows.length - 1, 'every frame of the trace').toBe(LOG.length);
  expect(rows[1].split(',').slice(0, 2)).toEqual(['1000000', '0000055B']);
  // another format from the list: candump (the box's keyboard search)
  const dump = await captureSave(page, async () => {
    await app.menu('File', /^Save Log File$/i);
    await page.waitForFunction(() => window.webSavvyCAN.modal().open, null, { timeout: 10000 });
    // a real click on the format box opens its list; typed letters pick the entry, Enter takes it
    const m = await hook(page, 'modal');
    await page.mouse.click(m.x + m.width / 2, m.y + 75);
    await page.waitForTimeout(400);
    await page.keyboard.type('Cand');
    await page.waitForTimeout(300);
    await page.keyboard.press('Enter');   // takes the entry (and, as Qt does, the dialog's OK)
    await page.waitForTimeout(400);
    if ((await hook(page, 'modal')).open) await clickIn(page, 'button', /^OK$/);
  });
  expect(dump.name).toMatch(/^SavvyCAN_.*\.log$/);
  expect(dump.text.trim().split('\n').length).toBe(LOG.length);
  expect(dump.text).toMatch(/55B#/);
  // Save Filtered Log File: the filtered trace
  const filtered = await captureSave(page, async () => {
    await app.menu('File', /^Save Filtered Log File$/i);
    await page.waitForFunction(() => window.webSavvyCAN.modal().open, null, { timeout: 10000 });
    await clickIn(page, 'button', /^OK$/);
  });
  expect(filtered.text.trim().split('\n').length - 1).toBe(LOG.length);
});

// ---- M9: the trace's right click "Add to a new graphing window" without a DBC
test('M9: "Add to a new graphing window" without a DBC opens Add New Graph with the ID and byte; Cancel leaves no empty tab', async ({ app, page }) => {
  test.setTimeout(120_000);
  const { writeCsv } = await import('../lib/retools.mjs');
  const { file } = writeCsv('usability-graph.csv', LOG);
  await app.open();
  await app.loadFile(file, LOG.length);
  await app.mainScreen();
  // a right click on the first row's Data cell, over its 4th byte (the data column starts at x ~ 487 at 1280 px)
  const before = (await hook(page, 'tabs')).tabs.length;
  await page.mouse.click(487 + 3 + 3 * 22 + 6, 67, { button: 'right' });
  await page.waitForTimeout(400);
  await app.click('menuitem', 'Add to a new graphing window');
  await page.waitForFunction(() => window.webSavvyCAN.graphDialog().open, null, { timeout: 10000 });
  const d = await hook(page, 'graphDialog');
  expect(d.txtID).toMatch(/^0x0*55B$/i);
  expect(d.txtStartBit, 'the byte clicked, as bits').toBe('24');
  expect(d.txtDataLen).toBe('8');
  await shot(page, 'm9-prefilled');
  expect((await hook(page, 'modal')).class).toBe('NewGraphDialog');
  await clickIn(page, 'button', /^Cancel$/);
  await page.waitForFunction(() => !window.webSavvyCAN.graphDialog().open, null, { timeout: 5000 });
  await page.waitForTimeout(300);
  expect((await hook(page, 'tabs')).tabs.length, 'no empty Graph tab left').toBe(before);
  // again, and Add this graph: a graph of that byte
  await page.mouse.click(487 + 3 + 3 * 22 + 6, 67, { button: 'right' });
  await page.waitForTimeout(400);
  await app.click('menuitem', 'Add to a new graphing window');
  await page.waitForFunction(() => window.webSavvyCAN.graphDialog().open, null, { timeout: 10000 });
  await clickIn(page, 'textbox');
  await page.keyboard.press('Enter');
  await page.waitForFunction(() => !window.webSavvyCAN.graphDialog().open, null, { timeout: 5000 });
  const g = await hook(page, 'graphState');
  expect(g.graphs).toBe(1);
  expect(g.series[0]).toMatchObject({ startBit: 24, numBits: 8 });
  expect(g.series[0].stored, 'one point per 0x55B frame').toBe(LOG.filter((f) => f.id === 0x55b).length);
});

// ---- M6 + m5: Frame Search lists its matches in its own tab; the typed ID counts without Enable
test('M6: Frame Search lists the matches (time, ID, data); a double click shows the frame in Frames; the typed ID is used', async ({ app, page }) => {
  test.setTimeout(120_000);
  const { writeCsv } = await import('../lib/retools.mjs');
  const { file } = writeCsv('usability-search.csv', LOG);
  await app.open();
  await app.loadFile(file, LOG.length);
  await app.menu('RE Tools', 'Frame Search');
  await page.waitForFunction(() => window.webSavvyCAN.search && window.webSavvyCAN.tabs().tabs.some((t) => t.class === 'SearchWindow'), null, { timeout: 10000 });
  // the ID typed by keyboard (no Enable ticked): only 0x55B
  const idBox = page.getByRole('textbox').first();
  await idBox.click({ force: true });
  await page.keyboard.type('0x55B');
  await app.click('button', /^Search$/);
  await page.waitForTimeout(500);
  const sr = await page.evaluate(() => window.webSavvyCAN.search());
  const want = LOG.filter((f) => f.id === 0x55b).length;
  expect(sr.count, 'the typed ID used without ticking Enable').toBe(want);
  expect(sr.results.length, 'listed in the tab').toBe(want);
  expect(sr.results[0]).toMatchObject({ id: '0x55B', data: '00 01 02 03 04 05 06 00' });
  await shot(page, 'm6-results');
  // a double click on the 3rd match: the Frames tab, its row selected
  await page.evaluate(() => window.webSavvyCAN.searchShow(2));
  await page.waitForTimeout(400);
  const t = await hook(page, 'tabs');
  expect(t.tabs[t.current].class, 'the Frames tab in front').toBe('MainWindow');
  expect((await page.evaluate(() => window.webSavvyCAN.search())).selectedRow, 'the match selected in the trace').toBe(sr.rows[2]);
  await shot(page, 'm6-shown-in-frames');
});

// ---- M7 + m1: the right panel at 800 px and 125 %; logging visible on every tab; the status bar's file text
for (const vp of [{ width: 1280, height: 800, dpr: 1 }, { width: 1024, height: 640, dpr: 1.25 }]) {
  test.describe(`M7 ${vp.width}x${vp.height}`, () => {
    test.use({ viewport: { width: vp.width, height: vp.height }, deviceScaleFactor: vp.dpr });
    test(`M7: ${vp.width}x${vp.height}: the right panel doesn't overlap; LOGGING whole, and on every tab`, async ({ app, page }) => {
      test.setTimeout(120_000);
      await app.open();
      await app.connect({ protocol: 'gvret', fd: false });
      await fake.setTraffic(page, 'leaf', { seconds: 30 });
      await app.startLog();
      await page.waitForTimeout(2500);
      const panel = await page.evaluate(() => window.webSavvyCAN.rightPanel());
      // no widget of the panel over another
      const boxes = panel.widgets.filter((w) => w.visible && w.height > 0);
      for (let i = 0; i < boxes.length; i++)
        for (let j = i + 1; j < boxes.length; j++) {
          const a = boxes[i], b = boxes[j];
          const overlap = a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
          expect(overlap, `${a.name} over ${b.name}`).toBe(false);
        }
      const log = boxes.find((w) => w.name === 'lblContMsg');
      expect(log.height, 'LOGGING: all four lines').toBeGreaterThanOrEqual(log.textHeight);
      await shot(page, `m7-${vp.width}-logging`);
      expect(await statusText(page), 'm1: a live capture').toMatch(/Live capture/);
      // another tab: the status bar shows logging
      await app.menu('RE Tools', 'Sniffer');
      await page.waitForTimeout(800);
      expect(await statusText(page)).toMatch(/LOGGING .* frames/);
      await shot(page, `m7-${vp.width}-logging-other-tab`);
      await app.mainScreen();
      await app.stopLog();
    });
  });
}

test('m3: Interpret Frames stays ticked after a reload', async ({ app, page }) => {
  await app.open();
  const box = await app.need(app.role('checkbox', 'Interpret Frames'), 'checkbox "Interpret Frames"');
  await app.setChecked(box, true);
  await app.reload();
  await expect(app.role('checkbox', 'Interpret Frames')).toBeChecked({ timeout: 10000 });
  await app.setChecked(app.role('checkbox', 'Interpret Frames'), false);
});
