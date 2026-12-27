// test/fallback3d.spec.ts — Canvas2D fallback coverage for the 3D ops
// (DrawSurface/DrawGrid3D/DrawSegs3D/DrawTris3D/DrawPoints3D/
// DrawBoxes3D). navigator.gpu is undefined in the page → the
// interpreter software-rasterizes; capture() reads back real pixels.
import { test, expect } from '@playwright/test';
import { createServer } from 'node:http';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';

const ROOT = new URL('..', import.meta.url).pathname;
const MIME: Record<string, string> = {
    '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript',
    '.wasm': 'application/wasm', '.ts': 'text/javascript' };

let server: ReturnType<typeof createServer>;
let port = 0;

test.beforeAll(async () => {
    server = createServer((req, res) => {
        const p = join(ROOT, decodeURIComponent((req.url ?? '/').split('?')[0]));
        try {
            const body = readFileSync(p);
            res.writeHead(200, {
                'content-type': MIME[p.slice(p.lastIndexOf('.'))] ??
                                'application/octet-stream' });
            res.end(body);
        } catch { res.writeHead(404); res.end(); }
    });
    await new Promise<void>(r => server.listen(0, r));
    port = (server.address() as any).port;
});
test.afterAll(() => server.close());

test('Canvas2D fallback rasterizes the 3D ops', async ({ page }) => {
    const errors: string[] = [];
    page.on('pageerror', e => errors.push(String(e)));
    page.on('console', m => { const t = m.text();
        if (!/404|favicon/.test(t)) errors.push('CON: ' + t.slice(0, 300)); });
    await page.goto(`http://localhost:${port}/demo/fallback3d.html`);
    await page.waitForFunction(
        () => (window as any).vpResult !== undefined ||
              (window as any).vpError !== undefined,
        { timeout: 60_000 });
    const res = await page.evaluate(() =>
        ({ ok: !(window as any).vpError,
           v: (window as any).vpResult ?? (window as any).vpError,
           s: (window as any).vpStats }));
    console.log('RESULT', JSON.stringify(res));
    console.log('ERRS', JSON.stringify(errors));
    expect(res.ok, `page error: ${res.v}`).toBe(true);
    const s = res.s as Record<string,
        { nonWhite: number; viridis: number; dark: number }>;
    for (const k of ['surface', 'scatter', 'bar3d', 'plot3d', 'trisurf']) {
        expect(s[k], `${k} produced no pixels`).toBeTruthy();
        // Each stage accumulates the previous plots, so every capture
        // must contain substantial rendered (non-background) content.
        expect(s[k].nonWhite,
               `${k}: only ${s[k].nonWhite} non-white px`).toBeGreaterThan(2000);
    }
    // The surface stage must show viridis colormap pixels.
    expect(s.surface.viridis,
           `surface: ${s.surface.viridis} viridis-ish px`)
        .toBeGreaterThan(500);
});
