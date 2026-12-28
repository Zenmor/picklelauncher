// The Pickle Launcher website: pages behind the playtime links

export interface Env {
  DB: D1Database;
  CREATE_LIMIT: { limit(options: { key: string }): Promise<{ success: boolean }> };
}

export interface Row {
  name: string;
  seconds: number;
  pack?: string; // "modrinth:<id>" or "flame:<id>", only until lookUp() has replaced it by the fields below
  url?: string;
  icon?: string;
  builtIn?: string; // one of BUILT_IN, instead of the icon
  color?: string;
  art?: string; // only the first row
}

/** What a look back knows besides the times. A look back over all time has only the worlds. */
export interface Recap {
  period: "all" | number; // a year
  longest?: { name: string; seconds: number };
  month?: number;
  day?: string;
  days?: number;
  sessions?: number;
  streak?: number;
  months?: number[]; // seconds, January first
  weekdays?: number[]; // seconds, Monday first
  hours?: number[]; // seconds, midnight first
  heat?: string; // a digit from 0 to 4 for every day of the year
  monthRows?: number[]; // the row played most in each month, -1 for nothing
  first?: { row: number; day: string }; // of the year
  multiplayer?: Multiplayer;
  worlds?: Worlds;
}

export interface Multiplayer {
  servers: number;
  seconds: number;
  messages: number;
  deaths: number;
  advancements: number;
  kills: number;
  topSeconds?: number; // on the server played most
  topDays?: number;
}

export interface Worlds {
  count: number;
  deaths: number;
  mobKills: number;
  blocksMined: number;
  kilometers: number;
  block?: Count; // mined most
  mob?: Count; // killed most
  killer?: Count; // killed the player most
}

export interface Count {
  name: string;
  count: number;
}

export interface Share {
  rows: Row[];
  recap: Recap | null;
  createdAt: number;
}

// the icons of the launcher, public/icons
const BUILT_IN = new Set(
  `
  bee bee_legacy brick brick_legacy chicken chicken_legacy creeper creeper_legacy diamond diamond_legacy dirt dirt_legacy enderman
  enderman_legacy enderpearl enderpearl_legacy fabricmc flame flame_legacy forge fox fox_legacy ftb_glow ftb_logo ftb_logo_legacy
  gear gear_legacy gold gold_legacy grass grass_legacy herobrine herobrine_legacy iron iron_legacy liteloader magitech
  magitech_legacy meat meat_legacy modrinth neoforged netherstar netherstar_legacy planks planks_legacy prismlauncher quiltmc
  skeleton skeleton_legacy squarecreeper squarecreeper_legacy steve steve_legacy stone stone_legacy tnt tnt_legacy
  `.trim().split(/\s+/),
);
const ICON_HOSTS = ["cdn.modrinth.com", "media.forgecdn.net"];
const MAX_CURSEFORGE = 12; // one request each
const LOOKUP_MS = 5000;
const MAX_BODY = 64 * 1024;
const MAX_ROWS = 200;
const MAX_ROW_NAME = 100;
const MAX_SECONDS = 100 * 365 * 24 * 3600;
const EMBED_ROWS = 5;

const PAGE_HEADERS = {
  "Content-Type": "text/html; charset=utf-8",
  "Content-Security-Policy": "default-src 'none'; style-src 'self' 'unsafe-inline'; font-src 'self'; img-src 'self' data: https://cdn.modrinth.com https://media.forgecdn.net; base-uri 'none'; form-action 'none'; frame-ancestors 'none'",
  "X-Content-Type-Options": "nosniff",
  "X-Robots-Tag": "noindex",
  "Referrer-Policy": "no-referrer",
  // short, so a deleted link is gone soon
  "Cache-Control": "public, max-age=60",
};

export function escapeHtml(text: string): string {
  return text.replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
}

// one line, without control and text direction characters
function cleanText(value: unknown, max: number): string | null {
  if (typeof value !== "string") return null;
  return Array.from(value.replace(/[\p{Cc}\p{Cf}\p{Zl}\p{Zp}]/gu, "").trim())
    .slice(0, max)
    .join("");
}

const isWhole = (value: unknown, min: number, max: number): value is number =>
  Number.isSafeInteger(value) && (value as number) >= min && (value as number) <= max;

const isDay = (value: unknown): value is string =>
  typeof value === "string" && /^\d{4}-\d\d-\d\d$/.test(value) && !Number.isNaN(Date.parse(value));

export function parseRecap(raw: any, rowCount: number): Recap | null {
  if (typeof raw !== "object" || raw === null) return null;
  if (raw.period !== "all" && !isWhole(raw.period, 2026, 2100)) return null;
  const recap: Recap = { period: raw.period };
  const m = raw.multiplayer;
  if (isWhole(m?.servers, 1, 100000) && ["seconds", "messages", "deaths", "advancements", "kills"].every((key) => isWhole(m[key], 0, 1e10)))
    recap.multiplayer = { servers: m.servers, seconds: m.seconds, messages: m.messages, deaths: m.deaths, advancements: m.advancements, kills: m.kills };
  if (recap.multiplayer && isWhole(m.topSeconds, 1, MAX_SECONDS) && isWhole(m.topDays, 1, 366)) Object.assign(recap.multiplayer, { topSeconds: m.topSeconds, topDays: m.topDays });
  const worlds = raw.worlds;
  if (isWhole(worlds?.count, 1, 100000) && ["deaths", "mobKills", "blocksMined", "kilometers"].every((key) => isWhole(worlds[key], 0, 1e12)))
    recap.worlds = { count: worlds.count, deaths: worlds.deaths, mobKills: worlds.mobKills, blocksMined: worlds.blocksMined, kilometers: worlds.kilometers };
  for (const key of ["block", "mob", "killer"] as const) {
    const name = cleanText(worlds?.[key]?.name, 60);
    if (recap.worlds && name && isWhole(worlds[key].count, 1, 1e12)) recap.worlds[key] = { name, count: worlds[key].count };
  }
  if (recap.period === "all") return recap;
  const longestName = cleanText(raw.longest?.name, MAX_ROW_NAME);
  if (longestName && isWhole(raw.longest.seconds, 1, MAX_SECONDS)) recap.longest = { name: longestName, seconds: raw.longest.seconds };
  if (isWhole(raw.month, 1, 12)) recap.month = raw.month;
  if (isDay(raw.day)) recap.day = raw.day;
  if (isWhole(raw.days, 1, 366)) recap.days = raw.days;
  if (isWhole(raw.sessions, 1, 1e6)) recap.sessions = raw.sessions;
  if (isWhole(raw.streak, 1, 366)) recap.streak = raw.streak;
  for (const [key, length] of [["months", 12], ["weekdays", 7], ["hours", 24]] as const) {
    const values = raw[key];
    if (Array.isArray(values) && values.length === length && values.every((v) => isWhole(v, 0, MAX_SECONDS))) recap[key] = values;
  }
  if (typeof raw.heat === "string" && /^[0-4]{365,366}$/.test(raw.heat)) recap.heat = raw.heat;
  if (Array.isArray(raw.monthRows) && raw.monthRows.length === 12 && raw.monthRows.every((v: unknown) => isWhole(v, -1, rowCount - 1))) recap.monthRows = raw.monthRows;
  if (isWhole(raw.first?.row, 0, rowCount - 1) && isDay(raw.first.day)) recap.first = { row: raw.first.row, day: raw.first.day };
  return recap;
}

export function parseShare(body: unknown): { rows: Row[]; recap: Recap | null } | null {
  if (typeof body !== "object" || body === null) return null;
  const { rows: rawRows, recap } = body as { rows?: unknown; recap?: unknown };
  if (!Array.isArray(rawRows) || rawRows.length === 0 || rawRows.length > MAX_ROWS) return null;
  const rows: Row[] = [];
  for (const raw of rawRows) {
    const rowName = cleanText(raw?.name, MAX_ROW_NAME);
    const seconds = raw?.seconds;
    if (!rowName || !Number.isSafeInteger(seconds) || seconds <= 0 || seconds > MAX_SECONDS) return null;
    const row: Row = { name: rowName, seconds };
    if (typeof raw.pack === "string" && /^(modrinth:[A-Za-z0-9]{8}|flame:[0-9]{1,10})$/.test(raw.pack)) row.pack = raw.pack;
    if (BUILT_IN.has(raw.icon)) row.builtIn = raw.icon;
    rows.push(row);
  }
  // the recap points at rows by their place
  const inOrder = rows.every((row, i) => i === 0 || rows[i - 1].seconds >= row.seconds);
  const parsed = parseRecap(recap, rows.length);
  if (parsed && !inOrder) {
    delete parsed.monthRows;
    delete parsed.first;
  }
  rows.sort((a, b) => b.seconds - a.seconds);
  return { rows, recap: parsed };
}

function safeImage(url: unknown): string | undefined {
  if (typeof url !== "string" || !URL.canParse(url)) return undefined;
  const parsed = new URL(url);
  return parsed.protocol === "https:" && ICON_HOSTS.includes(parsed.hostname) ? parsed.href : undefined;
}

async function getJson(url: string): Promise<any> {
  try {
    const response = await fetch(url, {
      headers: { "User-Agent": "Zenmor/picklelauncher (pickle.zenmor.xyz)" },
      signal: AbortSignal.timeout(LOOKUP_MS),
    });
    return response.ok ? await response.json() : null;
  } catch {
    return null;
  }
}

/** Icon, page and color of the modpacks. A pack that cannot be found stays a plain row. */
export async function lookUp(rows: Row[]): Promise<Row[]> {
  const ids = (type: string) => rows.filter((row) => row.pack?.startsWith(type + ":")).map((row) => row.pack!.slice(type.length + 1));
  const found = new Map<string, Partial<Row>>();
  const modrinth = async () => {
    const wanted = ids("modrinth");
    if (wanted.length === 0) return;
    const projects = await getJson(`https://api.modrinth.com/v2/projects?ids=${encodeURIComponent(JSON.stringify(wanted))}`);
    for (const project of Array.isArray(projects) ? projects : []) {
      if (typeof project?.slug !== "string") continue;
      const gallery: any[] = Array.isArray(project.gallery) ? project.gallery : [];
      found.set(`modrinth:${project.id}`, {
        url: `https://modrinth.com/modpack/${encodeURIComponent(project.slug)}`,
        icon: safeImage(project.icon_url),
        color: isWhole(project.color, 0, 0xffffff) ? `#${project.color.toString(16).padStart(6, "0")}` : undefined,
        art: safeImage(gallery.find((image) => image?.featured)?.raw_url),
      });
    }
  };
  // CurseForge's own API needs a key; this public mirror of it does not
  const curseForge = async (id: string) => {
    const project = await getJson(`https://api.cfwidget.com/${id}`);
    const url = project?.urls?.curseforge;
    if (typeof url === "string" && url.startsWith("https://www.curseforge.com/minecraft/"))
      found.set(`flame:${id}`, { url, icon: safeImage(project.thumbnail) });
  };
  await Promise.all([modrinth(), ...ids("flame").slice(0, MAX_CURSEFORGE).map(curseForge)]);
  return rows.map(({ pack, ...row }, i) => {
    const { art, ...extra } = found.get(pack ?? "") ?? {};
    return { ...row, ...extra, ...(i === 0 && art ? { art } : {}) };
  });
}

export function duration(seconds: number): string {
  if (seconds < 60) return `${seconds}s`;
  const minutes = Math.floor(seconds / 60);
  const hours = Math.floor(minutes / 60);
  if (hours === 0) return `${minutes}m`;
  return minutes % 60 === 0 || hours >= 100 ? `${hours.toLocaleString("en-US")}h` : `${hours}h ${minutes % 60}m`;
}

function page(title: string, head: string, body: string): string {
  return `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex">
<meta name="theme-color" content="#5bd67a">
<title>${escapeHtml(title)}</title>
<link rel="icon" href="/logo.svg">
<link rel="stylesheet" href="/site.css">
${head}
</head>
<body>
<header class="top"><img src="/logo.svg" alt="" width="28" height="28">Pickle Launcher</header>
<main>${body}</main>
</body>
</html>`;
}

const meta = (property: string, content: string) => `<meta property="${property}" content="${escapeHtml(content)}">`;
const image = (url: string, kind: string) =>
  `<img class="${kind}" src="${escapeHtml(url)}" alt="" loading="lazy" referrerpolicy="no-referrer">`;
/** What the launcher shows; a row without anything has its default icon. */
const iconUrl = (row: Row, origin = "") => (!row.builtIn && row.icon) || `${origin}/icons/${row.builtIn ?? "grass"}.png`;
const icon = (row: Row) => image(iconUrl(row), "icon");
const linked = (row: Row) =>
  row.url ? `<a href="${escapeHtml(row.url)}" rel="noopener nofollow">${escapeHtml(row.name)}</a>` : escapeHtml(row.name);

// colors of packs without one of their own
const SPARE = ["#5bd67a", "#e0a84f", "#6aa9e9", "#d9736a", "#b48be0", "#4fc1b5"];
const color = (row: Row, i: number) => row.color ?? SPARE[i % SPARE.length];
const number = (value: number) => value.toLocaleString("en-US");
const plural = (count: number, one: string, many: string) => `${number(count)} ${count === 1 ? one : many}`;
const dayName = (day: string) => new Date(day).toLocaleDateString("en-US", { month: "long", day: "numeric", timeZone: "UTC" });

function percent(part: number, whole: number): string {
  const value = (part / whole) * 100;
  return value < 1 ? "<1%" : `${Math.round(value)}%`;
}

function titleOf(share: Share): string {
  if (!share.recap) return "Minecraft Playtime";
  return share.recap.period === "all" ? "Minecraft So Far" : `${share.recap.period} in Minecraft`;
}

const monthName = (month: number, style: "long" | "short" = "long") =>
  new Date(Date.UTC(2001, month)).toLocaleDateString("en-US", { month: style, timeZone: "UTC" });

type Fact = [label: string, value: string, note?: string];

function facts(list: Fact[]): string {
  if (list.length === 0) return "";
  return `<dl class="facts">${list
    .map(([label, value, note]) => `<div><dt>${label}</dt><dd>${escapeHtml(value)}${note ? `<small>${escapeHtml(note)}</small>` : ""}</dd></div>`)
    .join("")}</dl>`;
}

/** Bars side by side; the longest one stands out. */
function bars(values: number[], labels: string[], above: string[] = []): string {
  const most = Math.max(...values);
  if (most === 0) return "";
  const items = values
    .map((value, i) => {
      const height = ((value / most) * 100).toFixed(1);
      return `<li${value === most ? ' class="most"' : ""} title="${duration(value)}">${above[i] ?? ""}<i style="height:${height}%"></i><span>${labels[i]}</span></li>`;
    })
    .join("");
  return `<ol class="bars${above.length > 0 ? " tall" : ""}">${items}</ol>`;
}

/** The slides of the launcher's look back, one below the other (RecapView.cpp). */
function slides({ rows, recap }: Share): string {
  if (!recap) return "";
  const total = rows.reduce((sum, row) => sum + row.seconds, 0);
  const result: string[] = [];
  const slide = (above: string, large: string, note: string, body: string) => {
    const at = (result.length + 1) % Math.min(rows.length, 5);
    result.push(`<section class="slide" style="--pack:${color(rows[at], at)}">${image(iconUrl(rows[at]), "echo")}
<h2><span>${above}</span> <strong>${escapeHtml(large)}</strong></h2>${note ? `<p>${escapeHtml(note)}</p>` : ""}${body}</section>`);
  };

  const m = recap.multiplayer;
  if (m) {
    const list: Fact[] = [["Chat Messages", number(m.messages), "sent"], ["Players Killed", number(m.kills)], ["Deaths", number(m.deaths)], ["Advancements", number(m.advancements)]];
    if (m.topSeconds && m.topDays) list.unshift(["Favorite Server", duration(m.topSeconds), `on ${plural(m.topDays, "day", "days")}`]);
    slide(`On ${plural(m.servers, "Server", "Servers")}`, duration(m.seconds), `${percent(Math.min(m.seconds, total), total)} of all playtime`, facts(list));
  }
  if (recap.period !== "all") {
    if (recap.heat && recap.days) {
      const first = (new Date(Date.UTC(recap.period, 0, 1)).getUTCDay() + 6) % 7; // Monday is 0
      const cells = Array.from(recap.heat, (level, day) => {
        const at = day + first;
        return `<rect class="h${level}" x="${Math.floor(at / 7) * 10}" y="${(at % 7) * 10}" width="8" height="8"/>`;
      }).join("");
      const list: Fact[] = [];
      if (recap.streak) list.push(["Longest Streak", plural(recap.streak, "day", "days"), "in a row"]);
      if (recap.day) list.push(["Most Active Day", dayName(recap.day)]);
      list.push(["On a Day Played", duration(Math.round(total / recap.days)), "on average"]);
      slide("Played On", plural(recap.days, "day", "days"), "", `<div class="calendar"><svg viewBox="0 0 538 68" role="img" aria-label="Every day of ${recap.period}">${cells}</svg></div>${facts(list)}`);
    }
    if (recap.months && recap.month) {
      const icons = recap.monthRows?.map((at) => (at >= 0 ? icon(rows[at]) : ""));
      slide("Biggest Month", monthName(recap.month - 1), `${duration(recap.months[recap.month - 1])} played`, bars(recap.months, recap.months.map((_, i) => monthName(i, "short")), icons));
    }
    if (recap.hours && recap.weekdays) {
      const hour = (value: number) => `${value % 12 || 12} ${value < 12 ? "AM" : "PM"}`;
      slide("Played Most Around", hour(recap.hours.indexOf(Math.max(...recap.hours))), "", `<div class="charts"><div><h3>Time of Day</h3>${bars(recap.hours, recap.hours.map((_, i) => (i % 6 === 0 ? hour(i) : "")))}</div><div><h3>Day of the Week</h3>${bars(recap.weekdays, ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"])}</div></div>`);
    }
    if (recap.longest) {
      const list: Fact[] = recap.sessions ? [["Times Played", number(recap.sessions)], ["Usual Session", duration(Math.round(total / recap.sessions)), "on average"]] : [];
      const start = recap.first;
      slide("Longest Session", duration(recap.longest.seconds), `in ${recap.longest.name}`, facts(list) + (start ? `<div class="start">${icon(rows[start.row])}<p>The year started on ${dayName(start.day)} with <b>${escapeHtml(rows[start.row].name)}</b></p></div>` : ""));
    }
  }
  const w = recap.worlds;
  if (w) {
    const list: Fact[] = [["Mobs Killed", number(w.mobKills)], ["Distance Traveled", `${number(w.kilometers)} km`], ["Deaths", number(w.deaths)]];
    if (w.block) list.push(["Mined Most", w.block.name, plural(w.block.count, "block", "blocks")]);
    if (w.mob) list.push(["Killed Most", w.mob.name, plural(w.mob.count, "kill", "kills")]);
    if (w.killer) list.push(["Killed By Most", w.killer.name, plural(w.killer.count, "time", "times")]);
    slide(`Mined in ${plural(w.count, "Singleplayer World", "Singleplayer Worlds")}`, plural(w.blocksMined, "block", "blocks"), "All time, not only this year", facts(list));
  }
  return result.join("\n");
}

/** The link preview in Discord: https://docs.discord.com/developers/link-previews/component-embeds */
export function discordEmbed(share: Share, url: string): string {
  const total = share.rows.reduce((sum, row) => sum + row.seconds, 0);
  const origin = new URL(url).origin;
  const text = (value: string) => value.replace(/[\\*_~`|[\]()<>#@:.-]/g, "\\$&");
  const name = (row: Row) => (row.url ? `[${text(row.name)}](${row.url})` : text(row.name));
  const display = (content: string) => ({ type: 10, content });
  const withIcon = (content: string, row: Row) => ({ type: 9, components: [display(content)], accessory: { type: 11, media: { url: iconUrl(row, origin) } } });
  const [first, ...others] = share.rows;
  const recap = share.recap;

  const played = `in ${plural(share.rows.length, "modpack or instance", "modpacks and instances")}`;
  const highlights: string[] = [];
  const m = recap?.multiplayer;
  if (m) {
    highlights.push(`### Multiplayer\n**${duration(m.seconds)}** on **${plural(m.servers, "server", "servers")}**\n**${number(m.messages)}** messages, **${number(m.kills)}** player kills, **${number(m.deaths)}** deaths`);
  }
  const year: string[] = [];
  if (recap?.month) year.push(`Biggest month: **${monthName(recap.month - 1)}**`);
  if (recap?.longest) year.push(`Longest session: **${duration(recap.longest.seconds)}**`);
  if (recap?.streak && recap.streak > 1) year.push(`Longest streak: **${recap.streak} days**`);
  if (year.length > 0) highlights.push(`### Highlights\n${year.join("\n")}`);

  const build = (sections: number, listed: number) => {
    const components: object[] = [];
    if (first.art) components.push({ type: 12, items: [{ media: { url: first.art } }] });
    components.push(
      display(`### [${titleOf(share)}](${url})\n# ${duration(total)} played\n-# ${recap?.days ? `on ${plural(recap.days, "day", "days")}, ` : ""}${played}`),
      { type: 14 },
      withIcon(`-# Most Played\n## ${name(first)}\n**${duration(first.seconds)}**, ${percent(first.seconds, total)} of all playtime`, first),
    );
    others.slice(0, sections).forEach((row, i) => components.push(withIcon(`**${i + 2}. ${name(row)}**\n${duration(row.seconds)}`, row)));
    const rest = others.slice(sections, listed).map((row, i) => `**${i + sections + 2}. ${name(row)}** ${duration(row.seconds)}`);
    if (rest.length > 0) components.push(display(rest.join("\n")));
    if (highlights.length > 0) components.push({ type: 14 }, ...highlights.map(display));
    components.push({ type: 1, components: [{ type: 2, style: 5, label: "See Everything", url }] });
    // many packs have a color too dark to see beside Discord's background
    const own = Number.parseInt((first.color ?? "#000000").slice(1), 16);
    const accent = Math.max(own >> 16, (own >> 8) & 255, own & 255) >= 128 ? own : 0x5bd67a;
    // "<" could end the script element
    return JSON.stringify({ component: { type: 17, accent_color: accent, components } }).replace(/</g, "\\u003c");
  };
  // Discord ignores more than 3,000 bytes: long names leave out packs
  for (const [sections, listed] of [[2, 4], [2, 2], [1, 1], [0, 0]]) {
    const json = build(sections, listed);
    if (new TextEncoder().encode(json).length <= 3000) return `<script id="discord:component-embed" type="application/json">${json}</script>`;
  }
  return "";
}

export function sharePage(share: Share, url: string): string {
  const total = share.rows.reduce((sum, row) => sum + row.seconds, 0);
  const title = titleOf(share);
  const lines = share.rows.slice(0, EMBED_ROWS).map((row, i) => `${i + 1}. ${row.name}: ${duration(row.seconds)}`);
  if (share.rows.length > EMBED_ROWS) lines.push(`and ${share.rows.length - EMBED_ROWS} more`);
  const [first, ...others] = share.rows;
  const head = [
    meta("og:site_name", "Pickle Launcher"),
    meta("og:type", "website"),
    meta("og:url", url),
    meta("og:title", `${title}: ${duration(total)}`),
    meta("og:description", lines.join("\n")),
    meta("og:image", iconUrl(first, new URL(url).origin)),
    discordEmbed(share, url),
  ].join("\n");

  const strip = share.rows.map((row, i) => `<i style="flex-grow:${row.seconds};--pack:${color(row, i)}" title="${escapeHtml(row.name)}"></i>`).join("");
  const runnersUp = others
    .slice(0, 2)
    .map(
      (row, i) =>
        `<li style="--pack:${color(row, i + 1)}">${icon(row)}<div><h3>${linked(row)}</h3><p><b>${duration(row.seconds)}</b><span>${percent(row.seconds, total)}</span></p></div></li>`,
    )
    .join("");
  const rest = others
    .slice(2)
    .map(
      (row, i) =>
        `<li style="--pack:${color(row, i + 3)}"><span class="rank">${i + 4}</span>${icon(row)}<span class="name">${linked(row)}</span><span class="share">${percent(row.seconds, total)}</span><b>${duration(row.seconds)}</b></li>`,
    )
    .join("");
  const date = new Date(share.createdAt).toLocaleDateString("en-US", { year: "numeric", month: "long", day: "numeric", timeZone: "UTC" });
  return page(
    title,
    head,
    `<section class="hero${first.art ? " has-art" : ""}" style="--pack:${color(first, 0)}">
${first.art ? image(first.art, "art") : image(iconUrl(first), "echo")}
<h1>${escapeHtml(title)}</h1>
<p class="total">${duration(total)}</p>
${total >= 2 * 86400 ? `<p>That is ${number(Math.round(total / 86400))} days without a break.</p>` : ""}
<div class="first">${icon(first)}<div><span>Most Played</span><h2>${linked(first)}</h2><p>${duration(first.seconds)}, ${percent(first.seconds, total)} of the time</p></div></div>
</section>
<div class="strip" aria-hidden="true">${strip}</div>
${runnersUp ? `<ol class="next">${runnersUp}</ol>` : ""}
${rest ? `<ol class="rest" start="4">${rest}</ol>` : ""}
${slides(share)}
<p class="made">Shared on ${date}</p>`,
  );
}

// also what the bare address shows, on purpose without a name or a logo: the site is only for people with a link
const NOT_FOUND = `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex">
<title>Nothing Here</title>
<link rel="icon" href="data:,">
<link rel="stylesheet" href="/site.css">
</head>
<body><main><div class="message"><h1>Nothing Here</h1><p>This link does not exist or was deleted.</p></div></main></body>
</html>`;

function notFound(): Response {
  return new Response(NOT_FOUND, { status: 404, headers: { ...PAGE_HEADERS, "Cache-Control": "no-store" } });
}

function json(body: unknown, status: number): Response {
  return Response.json(body, { status, headers: { "Cache-Control": "no-store" } });
}

function randomText(bytes: number): string {
  const data = crypto.getRandomValues(new Uint8Array(bytes));
  return btoa(String.fromCharCode(...data)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=/g, "");
}

async function sha256(text: string): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text));
  return Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");
}

// the body, or null once it is longer than allowed (Content-Length is only a claim)
async function readBody(request: Request): Promise<string | null> {
  if (!request.body) return "";
  const chunks: Uint8Array[] = [];
  let size = 0;
  for await (const chunk of request.body as unknown as AsyncIterable<Uint8Array>) {
    size += chunk.byteLength;
    if (size > MAX_BODY) return null;
    chunks.push(chunk);
  }
  return await new Blob(chunks).text();
}

async function create(request: Request, env: Env, origin: string): Promise<Response> {
  const { success } = await env.CREATE_LIMIT.limit({ key: request.headers.get("CF-Connecting-IP") ?? "unknown" });
  if (!success) return json({ error: "Too many links" }, 429);
  const text = await readBody(request);
  if (text === null) return json({ error: "Too large" }, 413);
  let body: unknown;
  try {
    body = JSON.parse(text);
  } catch {
    return json({ error: "Not JSON" }, 400);
  }
  const share = parseShare(body);
  if (!share) return json({ error: "Not a playtime list" }, 400);
  const rows = await lookUp(share.rows);
  const id = randomText(9);
  const token = randomText(24);
  await env.DB.prepare("INSERT INTO playtime_shares (id, token_hash, name, rows_json, recap_json, created_at) VALUES (?, ?, ?, ?, ?, ?)")
    .bind(id, await sha256(token), "", JSON.stringify(rows), JSON.stringify(share.recap), Date.now())
    .run();
  return json({ url: `${origin}/p/${id}`, token }, 201);
}

async function remove(request: Request, env: Env, id: string): Promise<Response> {
  const token = request.headers.get("Authorization")?.replace(/^Bearer /, "") ?? "";
  const result = await env.DB.prepare("DELETE FROM playtime_shares WHERE id = ? AND token_hash = ?")
    .bind(id, await sha256(token))
    .run();
  return result.meta.changes > 0 ? new Response(null, { status: 204 }) : json({ error: "Not found" }, 404);
}

async function show(env: Env, id: string, url: string): Promise<Response> {
  const row = await env.DB.prepare("SELECT rows_json, recap_json, created_at FROM playtime_shares WHERE id = ?")
    .bind(id)
    .first<{ rows_json: string; recap_json: string; created_at: number }>();
  if (!row) return notFound();
  const share = { rows: JSON.parse(row.rows_json) as Row[], recap: JSON.parse(row.recap_json) as Recap | null, createdAt: row.created_at };
  return new Response(sharePage(share, url), { headers: PAGE_HEADERS });
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);
    const isRead = request.method === "GET" || request.method === "HEAD";
    try {
      if (url.pathname === "/api/playtime" && request.method === "POST") return await create(request, env, url.origin);
      const api = url.pathname.match(/^\/api\/playtime\/([\w-]{12})$/);
      if (api && request.method === "DELETE") return await remove(request, env, api[1]);
      const link = url.pathname.match(/^\/p\/([\w-]{12})$/);
      if (link && isRead) return await show(env, link[1], url.origin + url.pathname);
      return notFound();
    } catch (error) {
      console.error("web error:", error instanceof Error ? error.message : String(error));
      return json({ error: "Something went wrong" }, 500);
    }
  },
};
