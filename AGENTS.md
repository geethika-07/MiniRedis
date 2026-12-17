# AGENTS.md – instructions for Codex

## Project
Mini Redis: a small Redis-like in-memory key-value database in C++17 with a React (Vite) dashboard.
This is a student resume project. It must be simple, clean, fully working and easy to explain in an interview.

## Architecture
React dashboard (Vite) --HTTP/JSON :8080--> C++ HTTP gateway --\
                                                               +--> CommandHandler --> Store --> append-only file
C++ TCP server (:6380, one thread per client) ----------------/

## Hard rules
- ALL database logic is in C++. No database logic in JavaScript or Python.
- The HTTP gateway (cpp-httplib, single header in backend/third_party/) contains NO database logic; it only calls CommandHandler.
- Store = std::unordered_map protected by a mutex.
- Every write is appended to an append-only file; the file is replayed on startup.
- Expiry is stored as an absolute timestamp so it survives restarts.
- Expired keys are removed lazily on access AND by a background sweeper thread.
- Commands: SET, GET, DEL, EXISTS, EXPIRE (seconds), PING. Quoted values supported: SET msg "hello world".
- Errors must be clear (unknown command, wrong arg count, bad number, missing key).
- Frontend: React + Vite + plain CSS only, dark theme, no mock data, no fake APIs, no unnecessary animation.
- Code must be modular and commented. No TODOs, no placeholder code, no unfinished features.
- Never claim something works unless you actually ran it. At the end of each phase, report what you tested and what you could not test.

## Folder structure
backend/{src,include,data,tests,third_party,CMakeLists.txt}
frontend/{src,public,package.json}
docs/   (phase prompts and notes)
README.md  .gitignore

## Working style
- Work on ONE phase at a time (see docs/PHASES.md). Do not start later phases.
- Keep files small and single-purpose. Prefer clarity over cleverness.
- Do not add dependencies beyond: cpp-httplib (backend) and react/react-dom/vite (frontend), unless I approve.
