// node --test web/test/web.test.ts [with BASE=http://127.0.0.1:8787 also against a running `wrangler dev`]
import assert from "node:assert/strict";
import test from "node:test";
import { discordEmbed, duration, lookUp, parseShare, sharePage } from "../src/index.ts";

test("durations", () => {
  assert.equal(duration(59), "59s");
  assert.equal(duration(3600), "1h");
  assert.equal(duration(3660), "1h 1m");
  assert.equal(duration(1234 * 3600 + 120), "1,234h");
});

test("bad input is refused", () => {
  for (const bad of [null, [], {}, { rows: [] }, { rows: [{ name: "", seconds: 1 }] }, { rows: [{ name: "a", seconds: -1 }] },
    { rows: [{ name: "a", seconds: "1" }] }, { rows: [null] }, 
    { rows: Array(201).fill({ name: "a", seconds: 1 }) }])
    assert.equal(parseShare(bad), null, JSON.stringify(bad)?.slice(0, 60));
});

test("rows are sorted and cleaned", () => {
  const share = parseShare({ rows: [{ name: "a", seconds: 1 }, { name: "b\u202e", seconds: 9 }] });
  assert.deepEqual(share, { recap: null, rows: [{ name: "b", seconds: 9 }, { name: "a", seconds: 1 }] });
});

test("names cannot inject markup", () => {
  const html = sharePage({ rows: [{ name: "</script><img src=x>", seconds: 60 }], recap: null, createdAt: 0 }, "https://x/p/1");
  assert.ok((html.match(/<\/script>/g) ?? []).length === 1 && !html.includes("<img src=x"));
});

test("recap and pack ids are checked", () => {
  const rows = [{ name: "a", seconds: 1, pack: "modrinth:../../x" }];
  assert.deepEqual(parseShare({ rows, recap: { period: 2027, month: 13, day: "x", days: 5, longest: { name: "a", seconds: 9 } } }), {
    rows: [{ name: "a", seconds: 1 }], recap: { period: 2027, days: 5, longest: { name: "a", seconds: 9 } } });
  assert.equal(parseShare({ rows, recap: { period: "x" } })?.recap, null);
});

test("recap charts are checked", () => {
  const months = Array(12).fill(5);
  const worlds = { count: 2, deaths: 1, mobKills: 5, blocksMined: 9, kilometers: 3, extra: "x", block: { name: "Stone", count: 7 }, mob: { name: "", count: 1 } };
  const recap = parseShare({ rows: [{ name: "a", seconds: 1 }], recap: { period: 2026, months, hours: [1], heat: "5".repeat(365), streak: 3, worlds } })?.recap;
  assert.deepEqual(recap, { period: 2026, months, streak: 3, worlds: { count: 2, deaths: 1, mobKills: 5, blocksMined: 9, kilometers: 3, block: { name: "Stone", count: 7 } } });
});

test("the Discord preview is valid, small and safe", () => {
  const row = (i: number) => ({ name: `</script>*[x](y)* ${"\u{1F952}".repeat(80)}${i}`, seconds: 100 - i, url: "https://modrinth.com/modpack/x", icon: "https://cdn.modrinth.com/x.png", color: "#0000ff" });
  for (const rows of [[row(1)], Array.from({ length: 20 }, (_, i) => row(i)), [{ name: "a", seconds: 60 }]]) {
    const html = discordEmbed({ rows, recap: { period: 2026, days: 3, month: 7 }, createdAt: 0 }, "https://x/p/1");
    const json = html.replace(/^<script[^>]*>/, "").replace(/<\/script>$/, "");
    assert.ok(json.length > 0 && !json.includes("<") && new TextEncoder().encode(json).length <= 3000);
    const { component } = JSON.parse(json);
    assert.equal(component.type, 17);
    assert.ok(component.components.every((c: any) => [1, 9, 10, 12, 14].includes(c.type)));
    assert.ok(!JSON.stringify(component).includes("*[x](y)*"));
  }
});

test("packs get their page and icon", async () => {
  const real = globalThis.fetch;
  globalThis.fetch = (async (url: string) => url.includes("modrinth")
    ? Response.json([{ id: "AAAAAAAA", slug: "good", icon_url: "https://evil.example/x.png", color: 255, gallery: [] }])
    : Response.json({ urls: { curseforge: "javascript:alert(1)" }, thumbnail: "https://media.forgecdn.net/a.png" })) as typeof fetch;
  try {
    assert.deepEqual(await lookUp([{ name: "a", seconds: 2, pack: "modrinth:AAAAAAAA" }, { name: "b", seconds: 1, pack: "flame:5" }]),
      [{ name: "a", seconds: 2, url: "https://modrinth.com/modpack/good", icon: undefined, color: "#0000ff" }, { name: "b", seconds: 1 }]);
    globalThis.fetch = (async () => { throw new Error("down"); }) as typeof fetch;
    assert.deepEqual(await lookUp([{ name: "a", seconds: 2, pack: "modrinth:AAAAAAAA" }]), [{ name: "a", seconds: 2 }]);
  } finally {
    globalThis.fetch = real;
  }
});

test("built-in icons", () => {
  const share = parseShare({ rows: [{ name: "a", seconds: 9, icon: "creeper" }, { name: "b", seconds: 1, icon: "../x" }], recap: { period: 2026, monthRows: Array(12).fill(1), first: { row: 2, day: "2026-01-01" } } })!;
  assert.equal(share.rows[0].builtIn, "creeper");
  assert.equal(share.rows[1].builtIn, undefined);
  assert.deepEqual(share.recap, { period: 2026, monthRows: Array(12).fill(1) });
  const html = sharePage({ ...share, createdAt: 0 }, "https://x/p/1");
  assert.match(html, /"url":"https:\/\/x\/icons\/creeper\.png"/);
  assert.match(html, /src="\/icons\/grass\.png"/);
});

const base = process.env.BASE;
test("create, show, delete", { skip: !base }, async () => {
  const rows = Array.from({ length: 7 }, (_, i) => ({ name: `Pack ${i}`, seconds: (7 - i) * 3600 }));
  const made = await fetch(`${base}/api/playtime`, { method: "POST", body: JSON.stringify({ rows }) });
  assert.equal(made.status, 201);
  const { url, token } = (await made.json()) as { url: string; token: string };
  const path = new URL(url).pathname;
  const html = await (await fetch(base + path)).text();
  assert.match(html, /og:title" content="Minecraft Playtime: 28h"/);
  assert.match(html, /and 2 more/);
  assert.match(html, /discord:component-embed/);
  const front = await fetch(base + "/");
  assert.equal(front.status, 404);
  assert.doesNotMatch(await front.text(), /pickle|launcher|logo/i);
  const api = `${base}/api/playtime/${path.split("/").pop()}`;
  assert.equal((await fetch(api, { method: "DELETE", headers: { Authorization: "Bearer wrong" } })).status, 404);
  assert.equal((await fetch(api, { method: "DELETE", headers: { Authorization: `Bearer ${token}` } })).status, 204);
  assert.equal((await fetch(base + path)).status, 404);
  assert.equal((await fetch(`${base}/api/playtime`, { method: "POST", body: "x".repeat(70000) })).status, 413);
  assert.equal((await fetch(`${base}/api/playtime`, { method: "POST", body: "x" })).status, 400);
});
