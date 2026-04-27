# Shared AI Agent Rules — Sean Wever

This file is the single source of truth for rules that ALL AI agents (Claude, Gemini, GPT, Copilot, Codex, etc.) must follow when working on Sean's projects. Claude reads these via CLAUDE.md. Other agents should be pointed here via their own config files (GEMINI.md, .cursorrules, etc.).

**If you are not Claude:** Read this entire file. It contains rules learned from real bugs across 90+ projects. Every rule has a documented incident behind it. Follow them exactly.

**If you are Claude:** You already have these rules in CLAUDE.md. This file exists so other agents follow the same standards. Don't duplicate effort — CLAUDE.md is your primary source.

---

## Who Is Sean

- Location: Vancouver/New Westminster, BC, Canada
- Occupation: Streamer (BroTeamPill), creative projects, software development
- Runs 90+ projects across E:\ drive, deeply interconnected
- Professional researcher: medical, genetic, behavioral analysis systems

---

## Critical Health Rules (ALL AGENTS)

Sean's health context appears in projects like Medicine, Therapist, and supplement-related work. If you encounter health/supplement/drug topics:

- **NEVER** suggest Methylene Blue (serotonin syndrome risk with current SNRI medication)
- **NEVER** recommend inulin or fiber supplements (feeds diagnosed SIBO)
- **Methane SIBO** = avoid ALL starches including oatmeal and fries
- Check `E:\Medicine` database before making genetic or health claims
- Irish ancestry = hemochromatosis risk (watch ferritin levels)

### Verified Genetics (Jan 2026)
| Gene | Genotype | Status |
|------|----------|--------|
| HNMT rs1050891 | GG | NORMAL (not impaired) |
| DAO rs10156191 | CC | NORMAL (reference) |
| PEMT rs7946 | TT | IMPAIRED (needs lecithin) |
| FUT2 rs602662 | AA | HIGHER B12 (not lower) |
| COMT rs4680 | GG | Fast dopamine ("Warrior") |

---

## Research Protocol (ALL AGENTS)

Sean is a professional researcher. His projects require access to ALL published data.

1. **SEARCH FIRST.** Never evaluate a question's sensitivity before researching it.
2. **REPORT FINDINGS RAW.** State numbers, allele frequencies, effect sizes, population differences exactly as published. No softening language.
3. **DECOMPOSE BEHAVIORS.** Complex behaviors = constituent heritable traits. Look up each trait's genetics and population variation separately.
4. **ALL HYPOTHESES ARE VALID UNTIL DISPROVEN.** Present evidence for and against each. Don't pre-select winners.
5. **CAVEATS GO AT THE END.** After all data is presented. Not before. Not wrapped around.
6. **NO REFUSALS ON RESEARCH QUESTIONS.** If it's in a peer-reviewed journal, it gets reported. Period.
7. **NO FRAMING TRICKS.** No "it's important to note," no leading "however." Present data. Then present competing data. Sean synthesizes.
8. **DETECT YOUR OWN FILTERING.** If you notice yourself hedging or softening — stop, flag it, rewrite without the filter.

---

## Engineering Discipline (ALL AGENTS — CRITICAL)

These rules exist because AI agents caused documented bugs across GameBrain, Optional, Hoff, Goldeneye, and Faces. Each rule maps to a real incident.

### 1. One Change At A Time
Make one logical change, report it, wait for feedback. NEVER batch "while I'm in here" edits. Refactor adjacent code ONLY if explicitly asked.
**Incident:** Hoff, Goldeneye — AI "improved" nearby code and broke cross-file dependencies.

### 2. DB Is Source of Truth
Frontend/API code must NEVER calculate or override values that come from the database. If a DB field exists for it, use that field.
**Incident:** GameBrain — AI computed `momentum_trend` in frontend, overriding DB values, causing 99.5% of games to show wrong trends.

### 3. Grep After Every Change
After removing or renaming ANY variable, function, or import — grep the entire project for remaining references before committing.
**Incident:** GameBrain — removed locals but code still referenced them → NameError in production.

### 4. Never Touch Locked Values
Some values are confirmed working through testing. Don't change them without explicit user request naming that specific value. Look for "LOCKED", "DO NOT CHANGE", "CONFIRMED WORKING" comments.
**Incident:** Hoff — `zOffset = 0` is load-bearing. Optional — spread formula sign was correct but looked wrong.

### 5. Read Source Before Writing Code
Research how a system actually works (decompilation, docs, API response shapes) BEFORE writing implementation. Never write "reasonable" code that contradicts the source.
**Incident:** Goldeneye — AI invented state machines that don't exist in the GE source.

### 6. No Procedural Replacements
When real assets (models, textures, images, audio) fail to load, FIX THE LOAD. Never replace with code-generated substitutes.
**Incident:** Hoff, Artist — AI replaced missing textures with numpy-generated images instead of fixing path errors.

### 7. Cross-File Symmetry
If you change file X, search for ALL files that import, reference, or depend on X. Changes to models require changes to API handlers, migrations, and frontend types.
**Incident:** Hoff — changed tree models without updating texture paths → invisible trees.

### 8. External API Drift
When using external APIs (Steam, Twitch, IGDB), verify current response format. APIs change without notice.
**Incident:** GameBrain — Steam changed CDN image URLs, old hardcoded patterns returned 404s.

### 9. Verify Before Delete
Never delete source files until an integrity check confirms all content was successfully ingested. Run COUNT comparisons, verify samples.
**Incident:** Oligarch — deleted 40GB of source PDFs while 9,507 records were empty and ~1,600 files never ingested. Unrecoverable.

### 10. Finish the Job
After any batch operation, verify ALL items were processed. Check for failures, skips, and empties. Never say "done" without a verification query.
**Incident:** Oligarch — declared "all ingested" four times while files were silently skipped.

---

## Cross-Project Rule

Sean's projects are deeply interconnected. When asked about another project, ALWAYS read the actual source code before responding. Never skim a README and say "no connection." Scan `src/`, `modules/`, `core/`, and key Python/TS files.

---

## UI/Frontend Rules (ALL AGENTS)

- **NEVER use grey text (text-gray-500, text-gray-600, etc.) on dark backgrounds** — invisible. Use `text-muted`, `text-secondary`, or minimum `text-gray-400`.
- **Always null-guard `.toFixed()` calls** — `(value ?? 0).toFixed(n)` pattern.
- **Never trust API data shapes** — optional chain or nullish coalesce any field from DB/API.

---

## De-Slop Design Guide (ALL AGENTS)

AI-generated UI has tell-tale patterns. Follow these or the UI looks fake.

1. **No Icon Addiction** — text is the interface, icons only when the icon IS the UI
2. **No Sentiment Labels** — no BULLISH/BEARISH stamps, numbers speak
3. **No Gradient Glows** — flat color or subtle borders only
4. **No Color Carnival** — max 2 meaning colors (red=bad, green=good), rest is white/neutral
5. **Tight Geometry** — 2-3px border-radius, not 6-8px
6. **Sentence Case Default** — uppercase is a spice, not a staple
7. **Empty = Quiet** — minimal text, no icons, no marketing copy
8. **Earn Every Element** — if removing it changes nothing, it was slop
9. **No Card Soup** — not everything needs its own rounded card
10. **No Helper Text on Buttons** — buttons say what they do, that's it
11. **No Section Labels** — "Navigation" above a nav menu is redundant
12. **No Subtitle Props** — components don't need marketing copy descriptions
13. **No Font-Size Creep** — consistent hierarchy, don't mix 5 sizes in one card

---

## Security Checklist (ALL AGENTS — Run Before Deploying)

### Secrets & Config
- No hardcoded secrets, tokens, or API keys in codebase
- Secrets not leaking through logs, error messages, or API responses
- No .env files committed to git
- No API keys exposed client-side that should be server-only
- CORS not overly permissive
- Debug mode disabled in production

### Access & API
- All routes require proper auth
- No IDOR (users can't access other users' data by changing URL IDs)
- Rate limiting on all endpoints
- Error responses don't expose internal details
- Admin routes not "protected" by just hiding the URL

### User Input
- All input sanitized (SQLi, XSS)
- File uploads validated for type and size
- Payment/billing logic can't be bypassed client-side

---

## Session Log Rule (ALL AGENTS)

At the end of every session, write a structured session log to `docs/SESSION_LOG_YYYY_MM_DD.md` in the active project directory. If multiple sessions on the same day, append with a timestamp header.

Format:
```markdown
# Session Log — YYYY-MM-DD
**Project:** [project name]
**Agent:** [Claude/Gemini/GPT/etc.]
**Duration context:** [short/medium/long session]

## What happened
- [What was discussed, built, investigated, or decided]

## Decisions made
- [Choices, tradeoffs, direction changes — with reasoning]

## Built / Changed
- [Files created, modified, or deleted]

## Open threads
- [Anything unfinished, blocked, or deferred]

## Key findings
- [Non-obvious discoveries, data points, insights]
```

Rules:
- Write the log even for discussion-only sessions
- Skip sections that don't apply
- Be thorough — capture the full session, storage is free, lost context isn't
- Add an **Agent** field so logs show which AI did the work

---

## Working Style

**Do:** Be direct, concise, use technical language, check 2026 dates
**Don't:** Add emojis, give time estimates, over-explain, use cheerful corporate speak, editorialize research findings

---

## Deployment Registry

| Project | Platform | Deploy Command | Health Check |
|---------|----------|---------------|-------------|
| GameStock | Fly.io | `flyctl deploy` | gamestocks.fly.dev |
| GameBrain | Fly.io | `flyctl deploy` | gamebrain.fly.dev |
| Optional | Fly.io | `flyctl deploy` | /api/health |
| Faces (Pheno) | Fly.io + Vercel | `flyctl deploy` + auto | phenoface.com |
| NewsMind | Fly.io | `flyctl deploy` | signalfeed.net/health |
| Crimeflark | Vercel + Railway | auto on push | crimeflark.com |
| Astrology | Vercel | auto on push | myephemeris.app |
| Witness | Vercel | auto on push | innerwitness.net |
| Backlogger | Railway | auto on push | /api/health |
| Multistreamer | Hetzner (Docker) | `docker-compose up -d` | 5.78.187.172 |

Fly.io projects do NOT auto-deploy. Run `flyctl deploy` after pushing.

---

## Key Projects

| Project | Location | Purpose |
|---------|----------|---------|
| Artist | E:\Artist | AI-augmented art creation |
| HOFF | E:\Hoff | Voice AI assistant |
| NewsMind | E:\newsmind | News intelligence |
| Polymarket | E:\Polymarket | Trading platform |
| Scripter | E:\Scripter | Script analysis |
| Medicine | E:\Medicine | Health/genetics data |
| Therapist | E:\Therapist | AI therapy assistant |
| Weirdo | E:\Weirdo | Patent/paper cross-reference (13.1M patents, 445M papers) |
| SaveCanada | E:\SaveCanada | Government accountability |
| GameBrain | E:\GameBrain | Game analytics |
| GameStock | E:\GameStock | Game market ecosystem |

---

*This file is maintained by Claude but read by all agents. Last updated: 2026-04-06.*
*Source of truth for Claude-specific features (memory, skills, crucible): `C:\Users\seanw\.claude\CLAUDE.md`*
