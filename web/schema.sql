-- Playtime links of Pickle Launcher
CREATE TABLE IF NOT EXISTS playtime_shares (
    id TEXT PRIMARY KEY,
    token_hash TEXT NOT NULL,
    name TEXT NOT NULL,
    rows_json TEXT NOT NULL,
    recap_json TEXT NOT NULL DEFAULT 'null',
    created_at INTEGER NOT NULL
);
