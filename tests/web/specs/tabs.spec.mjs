// Tabs instead of windows (owner 2026-10-30, RESOLVE.md "Tabs instead of windows"; wasm/windowtabs.h): in the browser
// every non-modal window (the graphing window, Frame Data Analysis, Temporal Graph, the connection window, ...) opens
// as a tab of the main window, in the menu bar row. The owner's report: a click on the main window beside a graph
// buried the graph (a page has no window manager). Here: a click beside a tool's content never loses it; the tab bar
// switches, reopens and closes; the main screen is always the first tab; a live graph keeps taking frames while its tab
// is in the background; many tabs stay reachable (elided, then the bar scrolls). Clicks are real mouse clicks on the
// places the test hook reports (webSavvyCAN.tabs()). Pictures: results/tabs/<theme>-<what>.png.
import { join } from 'node:path';
import { test, expect, fake, RESULTS } from '../lib/harness.mjs';

const tabs = (page) => page.evaluate(() => window.webSavvyCAN.tabs());
const current = async (page) => {
  const s = await tabs(page);
  return s.tabs[s.current];
};
const shot = (page, theme, what) => page.screenshot({ path: join(RESULTS, 'tabs', `${theme}-${what}.png`) });
/** Waits until a tab of this window class is the current one. */
async function waitCurrent(page, cls) {
  await page.waitForFunction((c) => {
    const s = window.webSavvyCAN.tabs();
    return s.tabs[s.current] && s.tabs[s.current].class === c;
  }, cls, { timeout: 15000 });
}
/** A real click on a tab (its middle, away from the close button). */
async function clickTab(page, index) {
  const t = (await tabs(page)).tabs[index];
  await page.mouse.click(t.x + Math.min(30, t.width / 3), t.y + t.height / 2);
  await page.waitForTimeout(300);
}
/** A real click on a tab's close button (it shows on the current and the hovered tab). */
async function clickClose(page, index) {
  const t = (await tabs(page)).tabs[index];
  await page.mouse.move(t.x + t.width / 2, t.y + t.height / 2);
  await page.waitForTimeout(200);
  await page.mouse.click(t.x + t.width - 6 - 9, t.y + t.height / 2);
  await page.waitForTimeout(400);
}
/** Share of pixels that differ between two screenshots' areas below the tab row (the page shown changed). */
async function areaDiffers(page, a, b) {
  return page.evaluate(async ([a64, b64]) => {
    const load = (s) => new Promise((r) => { const i = new Image(); i.onload = () => r(i); i.src = 'data:image/png;base64,' + s; });
    const [ia, ib] = await Promise.all([load(a64), load(b64)]);
    const c = new OffscreenCanvas(ia.width, ia.height), g = c.getContext('2d');
    g.drawImage(ia, 0, 0);
    const da = g.getImageData(0, 40, ia.width, ia.height - 80).data;
    g.drawImage(ib, 0, 0);
    const db = g.getImageData(0, 40, ia.width, ia.height - 80).data;
    let n = 0;
    for (let i = 0; i < da.length; i += 16) if (Math.abs(da[i] - db[i]) + Math.abs(da[i + 1] - db[i + 1]) + Math.abs(da[i + 2] - db[i + 2]) > 30) n++;
    return n / (da.length / 16);
  }, [a.toString('base64'), b.toString('base64')]);
}

// The four windows of the owner's report, each opened as its menu does.
const WINDOWS = [
  { name: 'graph', cls: 'GraphingWindow', open: (page) => page.evaluate(() => window.webSavvyCAN.addGraph(0x1da, 0, 8, true)) },
  { name: 'frameInfo', cls: 'FrameInfoWindow', open: (page, app) => app.menu('RE Tools', 'Frame Data Analysis') },
  { name: 'temporal', cls: 'TemporalGraphWindow', open: (page, app) => app.menu('RE Tools', 'Temporal Graph') },
  { name: 'connection', cls: 'ConnectionWindow', open: (page, app) => app.menu('Connection', 'Open Connection Window') },
];

for (const theme of ['light', 'dark']) {
  test.describe(theme, () => {
    test.use({ colorScheme: theme });

    test(`${theme}: a click beside a tool's content never buries it; the main screen is the first tab`, async ({ app, page }) => {
      test.setTimeout(180_000);
      await app.open();
      await app.setTheme(theme);
      await app.connect({ protocol: 'gvret', fd: false });
      await fake.setTraffic(page, 'leaf', { seconds: 4 });
      await page.waitForTimeout(1500);
      const main = await page.screenshot();
      let s = await tabs(page);
      expect(s.tabs.length, 'only the main screen open').toBe(1);
      expect(s.tabs[0], 'the first tab is the main screen').toMatchObject({ class: 'MainWindow', closable: false, current: true });
      for (const w of WINDOWS) {
        await w.open(page, app);
        await waitCurrent(page, w.cls);
        await page.waitForTimeout(600);
        s = await tabs(page);
        expect(s.topLevels, `${w.name}: no floating window (only the main window is a top-level)`).toBe(1);
        expect(s.pageWidth, `${w.name}: its page fills the width`).toBeGreaterThanOrEqual(1270);
        const before = await page.screenshot();
        if (w.name === 'graph') await shot(page, theme, 'graph');
        // The owner's click: on the page beside where the floating window used to be (its right half, the bottom; not on
        // a combo box: its list would take the next click).
        for (const [x, y] of [[1100, 450], [1200, 760], [640, 525]]) {
          await page.mouse.click(x, y);
          await page.waitForTimeout(250);
        }
        expect((await current(page)).class, `${w.name}: still the tab in front after clicks beside it`).toBe(w.cls);
        expect(await areaDiffers(page, main, await page.screenshot()), `${w.name}: its page is shown, not the main screen`).toBeGreaterThan(0.05);
        // to the main screen and back, by mouse on the tabs
        await clickTab(page, 0);
        expect((await current(page)).class, 'the main screen').toBe('MainWindow');
        expect(await areaDiffers(page, main, await page.screenshot()), 'the main screen is shown').toBeLessThan(0.2);
        await clickTab(page, (await tabs(page)).tabs.findIndex((t) => t.class === w.cls));
        expect((await current(page)).class, `${w.name}: back`).toBe(w.cls);
        expect(await areaDiffers(page, before, await page.screenshot()), `${w.name}: back as it was`).toBeLessThan(0.2);
      }
      s = await tabs(page);
      expect(s.tabs.map((t) => t.class), 'one tab each, the main screen first').toEqual(['MainWindow', ...WINDOWS.map((w) => w.cls)]);
      expect(s.tabs.map((t) => t.title)).toEqual(['Frames', 'Graph', 'Frame Data Analysis', 'Temporal Graph', 'Connection']);
      expect(s.tabs.every((t) => t.visible), 'every tab in view').toBe(true);
      await shot(page, theme, 'four-tools');
      await clickTab(page, 0);
      await shot(page, theme, 'four-tools-main');
    });

    test(`${theme}: reopening switches to the tab, close buttons close as SavvyCAN does`, async ({ app, page }) => {
      await app.open();
      await app.setTheme(theme);
      await app.menu('RE Tools', 'Frame Data Analysis');
      await waitCurrent(page, 'FrameInfoWindow');
      await clickTab(page, 0);
      // opened again from its menu: its tab comes to the front, no second one
      await app.menu('RE Tools', 'Frame Data Analysis');
      await waitCurrent(page, 'FrameInfoWindow');
      expect((await tabs(page)).tabs.length, 'one Frame Data Analysis tab').toBe(2);
      // graphing windows: SavvyCAN opens a new one each time, numbered tabs
      await page.evaluate(() => window.webSavvyCAN.addGraph(0x1da, 0, 8, true));
      await page.evaluate(() => window.webSavvyCAN.addGraph(0x1db, 0, 8, true));
      await page.waitForFunction(() => window.webSavvyCAN.tabs().tabs.length === 4, null, { timeout: 10000 });
      let s = await tabs(page);
      expect(s.tabs.map((t) => t.title).slice(2)).toEqual(['Graph', 'Graph 2']);
      // the close button: shown on the current tab, not on the others until hovered; the main screen has none
      expect(s.tabs[3].closeShown, 'close button on the current tab').toBe(true);
      expect(s.tabs[1].closeShown, 'no close button on a tab in the background').toBe(false);
      expect(s.tabs[0].closable).toBe(false);
      await page.mouse.move(s.tabs[1].x + s.tabs[1].width / 2, s.tabs[1].y + s.tabs[1].height / 2);
      await page.waitForTimeout(200);
      expect((await tabs(page)).tabs[1].closeShown, 'shown on the hovered tab').toBe(true);
      await shot(page, theme, 'hover');
      // close the current graph (its × by mouse): the tab on its left comes to the front (no tab on its right)
      await clickClose(page, 3);
      s = await tabs(page);
      expect(s.tabs.map((t) => t.title), 'the second graph closed').toEqual(['Frames', 'Frame Data Analysis', 'Graph']);
      expect(s.current).toBe(2);
      // close Frame Data Analysis from the background (hover, then its ×): SavvyCAN's close (the window's state: closed)
      await clickClose(page, 1);
      s = await tabs(page);
      expect(s.tabs.map((t) => t.class)).toEqual(['MainWindow', 'GraphingWindow']);
      expect((await page.evaluate(() => window.webSavvyCAN.frameInfo())).open, 'Frame Data Analysis closed').toBe(false);
      // reopened from its menu after the close: a tab again, working
      await app.menu('RE Tools', 'Frame Data Analysis');
      await waitCurrent(page, 'FrameInfoWindow');
      expect((await page.evaluate(() => window.webSavvyCAN.frameInfo())).open, 'Frame Data Analysis open again').toBe(true);
      // a click on the main screen tab's place never closes it (it has no close button)
      await clickClose(page, 0);
      expect((await tabs(page)).tabs[0].class).toBe('MainWindow');
    });
  });
}

test('a live graph keeps taking frames while its tab is in the background', async ({ app, page }) => {
  await app.open();
  await app.connect({ protocol: 'gvret', fd: false });
  await fake.setTraffic(page, 'leaf', { seconds: 10 });
  await page.waitForTimeout(1000);
  expect(await page.evaluate(() => window.webSavvyCAN.addGraph(0x1da, 0, 8, true))).toBe(true);
  await waitCurrent(page, 'GraphingWindow');
  await page.waitForTimeout(1000);
  await clickTab(page, 0);
  expect((await current(page)).class).toBe('MainWindow');
  const first = await page.evaluate(() => window.webSavvyCAN.graphState());
  await page.waitForTimeout(3000);
  const later = await page.evaluate(() => window.webSavvyCAN.graphState());
  expect(later.open, 'the graph is open (its tab in the background)').toBe(true);
  expect(later.points, `points grow in the background (${first.points} -> ${later.points})`).toBeGreaterThan(first.points + 200);
  expect(later.lastKey - first.lastKey, 'newer data (µs)').toBeGreaterThan(2e6);
  await clickTab(page, 1);
  const shown = await page.evaluate(() => window.webSavvyCAN.graphState());
  expect(Math.abs(shown.xUpper - shown.lastKey), 'it follows the end when shown again').toBeLessThan(1e6);
});

test('the connection window is a tab: clicks elsewhere keep it, its menu brings it back, connect specs close it', async ({ app, page }) => {
  await app.open();
  await app.menu('Connection', 'Open Connection Window');
  await waitCurrent(page, 'ConnectionWindow');
  await page.mouse.click(1200, 700);
  await page.mouse.click(640, 760);
  await page.waitForTimeout(300);
  expect((await current(page)).class, 'still in front').toBe('ConnectionWindow');
  await clickTab(page, 0);
  await app.menu('Connection', 'Open Connection Window');
  await waitCurrent(page, 'ConnectionWindow');
  expect((await tabs(page)).tabs.length, 'one connection tab').toBe(2);
  // Escape in a tab doesn't close it (a stray key would lose a tool)
  await page.keyboard.press('Escape');
  await page.waitForTimeout(300);
  expect((await current(page)).class).toBe('ConnectionWindow');
  await app.closeConnectionWindow();
  expect((await tabs(page)).tabs.map((t) => t.class)).toEqual(['MainWindow']);
});

test('many tabs stay reachable: they shrink to elided titles, then the bar scrolls; the page\'s reserve is kept', async ({ app, page }) => {
  await app.open();
  for (let i = 0; i < 12; i++) await page.evaluate(() => window.webSavvyCAN.addGraph(0x1da, 0, 8, true));
  await page.waitForFunction(() => window.webSavvyCAN.tabs().tabs.length === 13, null, { timeout: 20000 });
  let s = await tabs(page);
  expect(s.barLeft + s.barWidth, 'the bar stays in the row').toBeLessThanOrEqual(1280);
  expect(s.natural, 'they would want more than the row').toBeGreaterThan(s.barWidth);
  // every tab reachable: selected one by one from the last, each comes to the front and into view
  for (const i of [12, 6, 1, 0]) {
    await page.evaluate((k) => window.webSavvyCAN.selectTab(k), i);
    s = await tabs(page);
    expect(s.current).toBe(i);
    expect(s.tabs[i].visible, `tab ${i} scrolled into view`).toBe(true);
    // the main screen's tab is pinned: in view however the tools' tabs are scrolled
    expect(s.tabs[0].x, 'Frames pinned at the start of the bar').toBe(s.barLeft);
  }
  // the page's texts take the row's right end (website): the bar stops before them
  await page.evaluate(() => window.savvycanTopBar.setReserve(500));
  s = await tabs(page);
  expect(s.barLeft + s.barWidth, 'the bar ends before the reserve').toBeLessThanOrEqual(1280 - 500);
  await page.evaluate(() => window.savvycanTopBar.setReserve(0));
  // all closed again, one by one with their close buttons: back to the main screen only
  for (let n = 12; n > 0; n--) expect(await page.evaluate((k) => window.webSavvyCAN.closeTab(k), n)).toBe(true);
  s = await tabs(page);
  expect(s.tabs.map((t) => t.class)).toEqual(['MainWindow']);
  expect(s.current).toBe(0);
});

/** The page answers within 5 s (a hung page never answers an evaluate). */
const answers = (page) => Promise.race([page.evaluate(() => true), new Promise((r) => setTimeout(() => r(false), 5000))]);

test('reopening a window and clicking in it never hangs the page (screen-reader layer on)', async ({ app, page }) => {
  // the connection tab closed by connect(), opened again with a live connection, then a click in it: hung the page
  // through Qt's browser accessibility (focus passed to and fro with a covered page) before the fix in select()
  await app.open();
  await app.connect({ protocol: 'gvret', fd: false });
  await app.menu('Connection', 'Open Connection Window');
  await waitCurrent(page, 'ConnectionWindow');
  await app.click('checkbox', 'Enable Console');
  expect(await answers(page), 'the page answers after a click in the reopened connection tab').toBe(true);
  await app.click('checkbox', 'Enable Console');
  await app.closeConnectionWindow();
  // TESTING.md's old known issue: RE Tools > Frame Search again while it was open, then a click in it
  await app.menu('RE Tools', 'Frame Search');
  await waitCurrent(page, 'SearchWindow');
  await clickTab(page, 0);
  await app.menu('RE Tools', 'Frame Search');
  await waitCurrent(page, 'SearchWindow');
  await page.mouse.click(640, 400);
  await page.getByRole('button').last().click({ force: true, timeout: 5000 }).catch(() => {});
  expect(await answers(page), 'the page answers after clicks in Frame Search opened again').toBe(true);
  expect((await tabs(page)).tabs.filter((t) => t.class === 'SearchWindow').length, 'one Frame Search tab').toBe(1);
});

// ---- Usability study 2026-10-30 (M1, M2, M10, M11, m10): the bar at 1280 px, readable at many tabs, narrow pages.
/** Which tab the bar paints as current: the one whose body has the page's colour (the others the strip's). Sampled
 * at the tab's lower left, inside its padding (no text, no close button), with the mouse away from the bar. */
async function paintedCurrent(page) {
  await page.mouse.move(640, 500);
  await page.waitForTimeout(150);
  const s = await tabs(page);
  const png = await page.screenshot();
  return page.evaluate(async ([b64, s]) => {
    const img = await new Promise((r) => { const i = new Image(); i.onload = () => r(i); i.src = 'data:image/png;base64,' + b64; });
    const c = new OffscreenCanvas(img.width, img.height), g = c.getContext('2d');
    g.drawImage(img, 0, 0);
    const px = (x, y) => Array.from(g.getImageData(Math.round(x), Math.round(y), 1, 1).data.slice(0, 3));
    const pageColor = px(4, s.rowHeight + 4);
    const near = (a, b) => Math.abs(a[0] - b[0]) + Math.abs(a[1] - b[1]) + Math.abs(a[2] - b[2]) < 10;
    return s.tabs.map((t, i) => (t.visible && t.width > 10 && near(px(t.x + 4, t.y + t.height - 3), pageColor) ? i : -1)).filter((i) => i >= 0);
  }, [png.toString('base64'), s]);
}
/** No tab hidden while the bar has room: every tab in view, inside the bar, none under the pinned Frames tab. */
async function expectAllFit(page, what) {
  const s = await tabs(page);
  const pinRight = s.tabs[0].x + s.tabs[0].width;
  for (const [i, t] of s.tabs.entries()) {
    expect(t.visible, `${what}: tab ${i} "${t.title}" in view`).toBe(true);
    if (i > 0) expect(t.x, `${what}: tab ${i} not under the pinned tab`).toBeGreaterThanOrEqual(pinRight - 1);
  }
  return s;
}

/** Nothing of a tool tab right next to the pinned Frames tab unless a whole tab starts there (coordinator
 * 2026-11-01: a scrolled bar showed the end of a tab, "ra...", as if it came from under Frames). Geometry: no tool tab
 * cut by the tools' area's left edge (the first one in view starts exactly there). Pixels: the first 10 px right of
 * Frames are a tab's left padding or the strip, no text or icon. */
async function expectCleanRightOfFrames(page, what) {
  await page.mouse.move(640, 500);
  await page.waitForTimeout(150);
  const s = await tabs(page);
  const edge = s.tabs[0].x + s.tabs[0].width;   // the tools' area starts here
  for (const [i, t] of s.tabs.entries()) {
    if (i === 0 || t.width <= 0) continue;
    expect(t.x < edge && t.x + t.width > edge, `${what}: tab ${i} "${t.title}" cut at Frames' right edge (x ${t.x}..${t.x + t.width}, edge ${edge})`).toBe(false);
  }
  const first = s.tabs.slice(1).filter((t) => t.x >= edge).sort((a, b) => a.x - b.x)[0];
  if (first) expect(first.x - edge, `${what}: the first tab in view starts at Frames' right edge`).toBeLessThanOrEqual(1);
  const png = await page.screenshot();
  const busy = await page.evaluate(async ([b64, x0, y0, h]) => {
    const img = await new Promise((r) => { const i = new Image(); i.onload = () => r(i); i.src = 'data:image/png;base64,' + b64; });
    const c = new OffscreenCanvas(img.width, img.height), g = c.getContext('2d');
    g.drawImage(img, 0, 0);
    const d = g.getImageData(x0 + 1, y0 + 4, 10, h - 8).data;
    // against the region's first pixel (the tab's or the strip's background): text and icons differ from it strongly
    let n = 0;
    for (let i = 0; i < d.length; i += 4) {
      const lum = 0.3 * d[i] + 0.59 * d[i + 1] + 0.11 * d[i + 2];
      const base = 0.3 * d[0] + 0.59 * d[1] + 0.11 * d[2];
      if (Math.abs(lum - base) > 40) n++;
    }
    return n;
  }, [png.toString('base64'), edge, s.tabs[0].y, s.tabs[0].height]);
  expect(busy, `${what}: no text or icon pixels in the 10 px right of Frames`).toBeLessThanOrEqual(3);
}

const SEVEN = [['File', 'Preferences'], ['RE Tools', 'Flow View'], ['RE Tools', 'Frame Data Analysis'],
  ['RE Tools', 'Range State'], ['RE Tools', 'Capture Bisector'], ['RE Tools', 'DBC Comparison']];

for (const theme of ['light', 'dark']) {
  test(`M1/M2 ${theme}: at 1280x800 seven tabs shrink before the bar scrolls; the painted current tab is the shown one`, async ({ app, page }) => {
    test.setTimeout(120_000);
    await app.open();
    await app.setTheme(theme);
    for (const [top, item] of SEVEN) {
      await app.menu(top, item);
      await page.waitForTimeout(500);
      await app.mainScreen();   // the menus are on the main window's row; every tool opens from there
      await page.evaluate(() => window.webSavvyCAN.selectTab(window.webSavvyCAN.tabs().tabs.length - 1));
      await page.waitForTimeout(200);
      const s = await expectAllFit(page, `after ${item}`);
      expect(await paintedCurrent(page), `after ${item}: the painted current tab`).toEqual([s.current]);
    }
    let s = await tabs(page);
    expect(s.tabs.map((t) => t.title)).toEqual(['Frames', 'Preferences', 'Flow View', 'Frame Data Analysis', 'Range State',
      'Capture Bisector', 'DBC Comparison']);
    await page.screenshot({ path: join(RESULTS, 'tabs', `${theme}-seven-1280.png`) });
    // the page's texts take room and give it back (the website's bar): the tabs follow, nothing stays scrolled away
    for (const reserve of [450, 120, 0]) {
      await page.evaluate((r) => window.savvycanTopBar.setReserve(r), reserve);
      await page.waitForTimeout(200);
      s = await tabs(page);
      expect(s.barLeft + s.barWidth, `reserve ${reserve}: the bar before the page's texts`).toBeLessThanOrEqual(1280 - reserve);
      if (reserve === 0) await expectAllFit(page, `reserve back to 0`);
      expect(await paintedCurrent(page), `reserve ${reserve}: the painted current tab`).toEqual([s.current]);
    }
    // real clicks on tabs after the reflows: the painted tab follows
    for (const i of [2, 5, 1, 6]) {
      await clickTab(page, i);
      expect((await tabs(page)).current).toBe(i);
      expect(await paintedCurrent(page), `clicked tab ${i}: painted`).toEqual([i]);
    }
  });
}

test('M10: twelve tool tabs: at least 84 px, icons, the tab list reaches every tab; keyboard and middle click', async ({ app, page }) => {
  test.setTimeout(120_000);
  await app.open();
  for (const [top, item] of SEVEN) { await app.menu(top, item); await page.waitForTimeout(300); await app.mainScreen(); }
  for (const [top, item] of [['RE Tools', 'Sniffer'], ['RE Tools', 'Temporal Graph'], ['RE Tools', 'Single/Multi State'],
    ['RE Tools', 'File Comparison'], ['RE Tools', 'Frame Search'], ['File', 'DBC File Manager']]) {
    await app.menu(top, item); await page.waitForTimeout(300); await app.mainScreen();
  }
  let s = await tabs(page);
  expect(s.tabs.length, 'twelve tools and the main screen').toBe(13);
  for (const t of s.tabs.slice(1)) expect(t.width, `"${t.title}" at least 84 px`).toBeGreaterThanOrEqual(84);
  expect(s.tabs.map((t) => t.title)).toContain('Single/Multi State');
  expect(s.tabs.map((t) => t.title)).toContain('File Comparison');
  await page.screenshot({ path: join(RESULTS, 'tabs', 'twelve-1280.png') });
  await expectCleanRightOfFrames(page, 'Frames in front');
  // a tool in front (the bar scrolled to it), and the bar scrolled by the wheel
  await page.evaluate(() => window.webSavvyCAN.selectTab(6));
  await page.waitForTimeout(300);
  await expectCleanRightOfFrames(page, 'tab 6 in front');
  await page.evaluate(() => window.webSavvyCAN.selectTab(12));
  await page.waitForTimeout(300);
  await expectCleanRightOfFrames(page, 'the last tab in front');
  await page.screenshot({ path: join(RESULTS, 'tabs', 'twelve-1280-last.png') });
  s = await tabs(page);
  await page.mouse.move(s.barLeft + s.barWidth / 2, s.tabs[0].y + 10);
  const firstInView = async () => (await tabs(page)).tabs.findIndex((t, i) => i > 0 && t.visible);
  const atEnd = await firstInView();
  for (const dy of [-120, -120, 120]) {
    await page.mouse.wheel(0, dy);
    await page.waitForTimeout(250);
    await expectCleanRightOfFrames(page, `after the wheel (${dy})`);
  }
  // the bar's left arrow (at its end, before the tab list): one whole tab back, clean at Frames
  s = await tabs(page);
  const barRight = s.barLeft + s.barWidth;
  const before = await firstInView();
  // the two arrows share what is right of the tabs' area (their size is the style's): the left one is the first half
  const areaEnd = Math.max(...s.tabs.slice(1).filter((t) => t.visible).map((t) => t.x + t.width));
  await page.mouse.click(areaEnd + (barRight - areaEnd) / 4, s.tabs[0].y + s.tabs[0].height / 2);
  await page.waitForTimeout(300);
  expect((await tabs(page)).tabs.length, 'the arrow closed nothing').toBe(s.tabs.length);
  await page.screenshot({ path: join(RESULTS, 'tabs', 'twelve-1280-arrow.png') });
  await expectCleanRightOfFrames(page, 'after the left arrow');
  expect(await firstInView(), 'the left arrow: one whole tab back').toBe(before - 1);
  void atEnd;
  await page.screenshot({ path: join(RESULTS, 'tabs', 'twelve-1280-wheel.png') });
  // the tab list: a real click on its button, a tab picked from it
  expect(s.listButton.visible, 'the tab list button').toBe(true);
  await page.mouse.click(s.listButton.x + s.listButton.width / 2, s.listButton.y + s.listButton.height / 2);
  await page.waitForTimeout(400);
  await page.screenshot({ path: join(RESULTS, 'tabs', 'twelve-list.png') });
  await page.getByRole('menuitem', { name: /^Range State$/ }).last().click({ force: true });
  await page.waitForTimeout(300);
  s = await tabs(page);
  expect(s.tabs[s.current].title, 'picked from the list').toBe('Range State');
  expect(s.tabs[s.current].visible, 'and in view').toBe(true);
  // Alt+Shift+Right / Left switch tabs (Chrome keeps Ctrl+Tab and Ctrl+PageUp/Down)
  // the keyboard in a text field of the main screen (a real click), where a line edit would take the arrows itself.
  // (With the screen-reader layer on, the keyboard follows the element clicked: after a switch it is clicked again.)
  await clickTab(page, 0);
  const filter = await page.getByRole('textbox').last().boundingBox();   // the main screen's "Filter IDs..."
  const keyFromFrames = async (key) => {
    await clickTab(page, 0);
    await page.mouse.click(filter.x + 20, filter.y + filter.height / 2);
    await page.waitForTimeout(200);
    await page.keyboard.press(key);
    await page.waitForTimeout(300);
    return (await tabs(page)).current;
  };
  // (one key per page here: with the screen-reader layer on, the keyboard doesn't come back to the app after the
  // switch moved the focus to another page's elements; Alt+Shift+Right: the next test)
  expect(await keyFromFrames('Alt+Shift+ArrowLeft'), 'Alt+Shift+Left: round to the last tab').toBe(12);
  // a middle click closes a tab (as Chrome)
  s = await tabs(page);
  const t = s.tabs.findLast((x) => x.visible && x.closable && x.width > 40);   // one in view (the bar is scrolled)
  await page.mouse.move(t.x + 20, t.y + t.height / 2);
  await page.mouse.down({ button: 'middle' });
  await page.waitForTimeout(80);
  await page.mouse.up({ button: 'middle' });
  await page.waitForTimeout(400);
  expect((await tabs(page)).tabs.length, 'middle click closed it').toBe(12);
});

test('m10: Alt+Shift+Right switches to the next tab (from a text field)', async ({ app, page }) => {
  await app.open();
  for (const [top, item] of SEVEN.slice(1, 3)) { await app.menu(top, item); await page.waitForTimeout(300); await app.mainScreen(); }
  await clickTab(page, 0);
  const filter = await page.getByRole('textbox').last().boundingBox();
  await page.mouse.click(filter.x + 20, filter.y + filter.height / 2);
  await page.waitForTimeout(200);
  await page.keyboard.press('Alt+Shift+ArrowRight');
  await page.waitForTimeout(300);
  expect((await tabs(page)).current).toBe(1);
});

for (const vp of [{ width: 390, height: 844 }, { width: 768, height: 1024 }]) {
  test.describe(`M11 narrow ${vp.width}`, () => {
    test.use({ viewport: vp });
    test(`M11: ${vp.width} px: the page says it is a desktop tool; the current tab is always in view`, async ({ app, page }) => {
      test.setTimeout(120_000);
      await app.open();
      let s = await tabs(page);
      expect(s.narrowNotice, 'the desktop-tool notice').toBe(true);
      for (const [top, item] of [['RE Tools', 'Sniffer'], ['RE Tools', 'Flow View'], ['Connection', 'Open Connection Window']]) {
        await app.menu(top, item);
        await page.waitForTimeout(500);
        s = await tabs(page);
        expect(s.tabs[s.current].visible, `${item}: its tab in view`).toBe(true);
        expect(s.tabs[s.current].x + s.tabs[s.current].width, `${item}: inside the page`).toBeLessThanOrEqual(vp.width);
        await app.mainScreen();
      }
      await page.screenshot({ path: join(RESULTS, 'tabs', `narrow-${vp.width}.png`) });
    });
  });
}
