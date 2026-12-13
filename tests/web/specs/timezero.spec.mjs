// Times count from the first frame received (owner 2026-12-13, RESOLVE.md): the first frame of a session is at 0,
// also after Clear Frames; the frames after it are spaced as the device stamped them (no jump when GVRET's time
// sync answer arrives). And Disconnect: the status bar no longer says "Connected to 1 bus", the port is closed.
import { test, expect, fake, settle } from '../lib/harness.mjs';

const increasing = (ts) => ts.findIndex((t, i) => i > 0 && t < ts[i - 1]);
const statusText = async (page) => (await page.evaluate(() => window.webSavvyCAN.statusBar())).map((l) => l.text).join(' | ');

test.describe('time zero', () => {
  test.use({ fakeOptions: { serial: { device: { record: true } } } });

  test('the first frame is at 0, Clear Frames starts at 0 again, no jump; Disconnect frees the port', async ({ app, page }) => {
    test.setTimeout(90000);
    await app.open();
    // a device clock far from 0, and traffic already on the bus when connecting (frames before the time sync answer)
    await page.evaluate(() => window.__rc1.setClock(1234567890));
    await fake.setTraffic(page, 'leaf');
    await app.connect({ protocol: 'gvret', fd: false });
    await page.waitForTimeout(3000);
    await fake.setTraffic(page, 'idle');
    await settle(page);
    await page.waitForTimeout(500);

    const a = await fake.appStats(page);
    expect(a.framesReceived).toBeGreaterThan(1000);
    const tail = await page.evaluate((n) => window.webSavvyCAN.traceTail(n), a.framesReceived);
    const ts = tail.map((f) => f.time);
    expect(ts[0], 'the first frame received is at 0').toBe(0);
    expect(increasing(ts), 'first frame whose time goes back (-1: none)').toBe(-1);
    // spaced as the device stamped them: the frames shown are the last ones the device sent
    const sent = (await fake.recorded(page)).slice(-tail.length);
    expect(tail.map((f) => f.id)).toEqual(sent.map((f) => f.id));
    expect(ts.map((t) => t - ts[0]), 'spaced as the device stamped them (no jump at the time sync)')
      .toEqual(sent.map((f) => f.tsUs - sent[0].tsUs));
    expect(ts[ts.length - 1], 'about 3 s of bus').toBeLessThan(6e6);

    // Clear Frames, a pause, then the bus again: from 0.
    await page.getByRole('button', { name: /^Clear Frames$/ }).first().click({ force: true });
    await page.waitForTimeout(2000);
    expect((await fake.appStats(page)).framesReceived, 'trace cleared').toBe(0);
    await fake.setTraffic(page, 'leaf');
    await page.waitForTimeout(1500);
    await fake.setTraffic(page, 'idle');
    await settle(page);
    await page.waitForTimeout(500);
    const b = await fake.appStats(page);
    const ts2 = (await page.evaluate((n) => window.webSavvyCAN.traceTail(n), b.framesReceived)).map((f) => f.time);
    expect(ts2.length).toBeGreaterThan(300);
    expect(ts2[0], 'after Clear Frames the first frame is at 0 again').toBe(0);
    expect(increasing(ts2)).toBe(-1);
    expect(ts2[ts2.length - 1]).toBeLessThan(4e6);

    // Disconnect: the status bar and the port.
    expect(await statusText(page)).toMatch(/Connected to 1 bus\b/);
    await app.disconnect();
    await expect.poll(() => statusText(page), { timeout: 5000 }).toMatch(/Not connected/);
    expect(await statusText(page)).not.toMatch(/Connected to 1 bus/);
    const open = await page.evaluate(async () => (await navigator.serial.getPorts()).map((p) => !!p.readable));
    expect(open, 'the port is closed').toEqual([false]);
  });
});
