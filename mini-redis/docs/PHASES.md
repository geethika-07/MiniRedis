# Codex phase prompts

Paste one prompt at a time into Codex (VS Code extension). Finish and verify each phase before starting the next.
See the chat with Claude for the full, annotated list; the short versions are below.

1. Phase 1 – Core Store + CommandHandler + tokenizer (+ unit tests)
2. Phase 2 – Persistence (append-only file, replay) + expiry (lazy + sweeper)
3. Phase 3 – TCP server (thread per client) + main()
4. Phase 4 – HTTP gateway (cpp-httplib) + all /api endpoints
5. Phase 5 – Backend test script (all commands, multi-client, restart persistence)
6. Phase 6 – Frontend foundation (Vite, layout, sidebar, API client, polling hook)
7. Phase 7 – Frontend pages (Dashboard, Key-Value Store, Commands, Server Status)
8. Phase 8 – Integration check (frontend <-> backend)
9. Phase 9 – README, Windows/VS Code instructions, packaging zip, tested/untested list
