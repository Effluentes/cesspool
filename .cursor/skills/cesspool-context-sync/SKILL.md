---
name: cesspool-context-sync
description: Sync cesspool file-backed memory (.ai/MEMORY.md, .ai/MAP.md), journal (.ai/journal/), ADRs (docs/adr/), and modular docs (docs/) after code changes.
disable-model-invocation: true
---

# Cesspool Context & Memory Sync

## Start-of-Session Load
1. Read `.ai/MEMORY.md` and `.ai/MAP.md` first (do not run broad `Glob` searches).
2. Read `.ai/journal/README.md` and the newest `.ai/journal/YYYY-MM-DD_*.md` entry.
3. Load specific docs from `docs/README.md` only when relevant to the task.

## End-of-Task Sync Checklist
- [ ] Create `.ai/journal/YYYY-MM-DD_<topic>.md` and prepend its link in `.ai/journal/README.md`.
- [ ] Update `.ai/MEMORY.md` (keep < 110 lines) and `.ai/MAP.md` if files, priorities, timers, or NVS schema changed.
- [ ] Update `docs/backlog/improvements.md` and the affected file in `docs/architecture/`.
- [ ] Add `docs/adr/adr_NNN_<name>.md` + row in `docs/adr/README.md` for structural decisions.
- [ ] Keep all repository files strictly in English; never claim unrun verification.
