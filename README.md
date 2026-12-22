# Mini Redis

A small Redis-like in-memory key-value database written in **C++17**, with a **React** dashboard to operate it.

It is a learning project: simple, readable, and fully working rather than feature-complete. You can talk to it with a raw TCP client (like `telnet`/`netcat`), over an HTTP/JSON API, or through the browser dashboard.

## Features

- Commands: `SET`, `GET`, `DEL`, `EXISTS`, `EXPIRE` (seconds), `PING`, plus `QUIT` to close a TCP connection
- Quoted values: `SET msg "hello world"`
- Key expiry: removed lazily on access **and** by a background sweeper thread
- Persistence: every write goes to an append-only file, replayed on startup. Expiry is stored as an absolute timestamp, so it survives restarts
- Many simultaneous clients (one thread per TCP client, mutex-protected data)
- HTTP/JSON gateway for the browser, with no database logic of its own
- Dashboard with live stats and charts, a key browser, a command console and a server status page. Every number comes from the real backend; there is no mock data

## Tech stack

| Part | Technology |
|---|---|
| Database, TCP server, HTTP gateway | C++17, CMake, `std::thread`, `std::mutex` |
| HTTP layer | [cpp-httplib](https://github.com/yhirose/cpp-httplib) (single header, in `backend/third_party/`) |
| Dashboard | React 18, Vite, plain CSS (no UI or chart libraries) |
| Tests | Assert-based C++ unit tests (CTest), PowerShell backend script, Node integration script |

## Architecture

```
React dashboard (Vite, :5173)
      |  HTTP + JSON (port 8080)
      v
C++ HTTP gateway --+
                   +--> CommandHandler --> Store --> append-only file
C++ TCP server  ---+
(port 6380, one thread per client)
```

- **TCP server** reads one command per line, so `telnet` or `netcat` work.
- **HTTP gateway** exists because browsers cannot open raw TCP sockets. It converts HTTP/JSON requests into commands and calls the same `CommandHandler` as the TCP server.
- **CommandHandler** parses a command line, runs it against the store and returns the reply text.
- **Store** is an `std::unordered_map` protected by a mutex.
- **Append-only file** records every write so data can be rebuilt on startup.

All database logic is in C++. The dashboard only displays data and sends commands.

## Folder structure

```
MiniRedis/
  backend/
    include/        header files
    src/            store, tokenizer, command_handler, aof, tcp_server,
                    socket_compat, http_gateway, json_util, main
    tests/          unit tests, TCP/HTTP tests, run_backend_tests.ps1
    third_party/    httplib.h (cpp-httplib)
    data/           append-only file lives here at runtime
    CMakeLists.txt
  frontend/
    src/
      api/          client.js (all backend calls)
      components/   Card, StatCard, DataTable, LineChart, Sidebar, ...
      hooks/        usePolling.js
      pages/        Dashboard, KeyValueStore, Commands, ServerStatus
      styles/       base.css, layout.css, pages.css
      utils/        format.js
    scripts/        integration-check.mjs
    package.json
  docs/             design brief and reference screenshots
  README.md
```

## Build and run

### Prerequisites

- A C++17 compiler (MSVC 2022 Build Tools, or a modern g++/clang)
- CMake 3.15 or newer
- Node.js 18 or newer (this project was built with Node 22)

### 1. Build and start the backend

```
cd backend
cmake -S . -B build
cmake --build build --config Release
```

Run the server (the executable is in `build\` or `build\Release\`, depending on your generator):

```
.\build\mini_redis_server.exe
```

You should see a line like:

```
MiniRedis TCP server listening on 127.0.0.1:6380; data file: data/mini-redis.aof; keys restored: 0; skipped log lines: 0
```

Options:

| Flag | Default | Meaning |
|---|---|---|
| `--tcp-port` | 6380 | TCP port |
| `--http-port` | 8080 | HTTP gateway port |
| `--data-file` | `data/mini-redis.aof` | Append-only file path |
| `--bind-all` | off (127.0.0.1 only) | Listen on all network interfaces |

Stop it with **Ctrl+C**; it shuts down cleanly.

### 2. Start the dashboard

In a second terminal:

```
cd frontend
npm install
npm run dev
```

Open the address Vite prints (usually http://localhost:5173). The dev server forwards `/api` requests to the backend on port 8080.

To make a production build: `npm run build` (output in `frontend/dist`).

## Windows and VS Code setup

1. Install the tools (PowerShell):
   ```
   winget install Git.Git
   winget install OpenJS.NodeJS.LTS
   winget install Kitware.CMake
   winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
   ```
2. Install the VS Code extensions: **C/C++** (`ms-vscode.cpptools`) and **CMake Tools** (`ms-vscode.cmake-tools`).
3. Open a terminal where the MSVC compiler is available. Either use **Developer PowerShell for VS 2022** from the Start menu, or in any PowerShell run:
   ```
   & "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64
   ```
   Check it with `cl` (it should print the Microsoft compiler banner).
4. From that same terminal, run `code .` in the project folder so VS Code inherits the compiler.
5. Build and run the backend and the dashboard as described above, using two VS Code terminals.

## Using the dashboard

| Page | What it does |
|---|---|
| **Dashboard** | Server status, total keys, commands executed, active TCP clients, uptime, and live charts (keys, commands per second, clients, API latency) built from real polled samples |
| **Key-Value Store** | `SET` form with optional expiry, a lookup card with `GET` / `EXISTS` / `DELETE`, an `EXPIRE` form, and a filterable, sortable table of all keys with value and remaining time. Click a row for the detail panel |
| **Commands** | Terminal-style console. Type any supported command, press Enter, use the up/down arrows for history. `help` and `clear` are handled in the browser |
| **Server Status** | Connection state, response latency (latest and min/avg/max), ports, data file, counters, and a help card when the backend is offline |

If the backend stops, the sidebar dot turns red and an offline banner appears. The pages recover automatically when the server comes back.

## Example commands

Start the backend, then in another PowerShell window use the built-in TCP client:

```powershell
$c = New-Object Net.Sockets.TcpClient("127.0.0.1",6380)
$s = $c.GetStream(); $w = New-Object IO.StreamWriter($s); $r = New-Object IO.StreamReader($s); $w.AutoFlush = $true
$w.WriteLine("PING"); $r.ReadLine()
$w.WriteLine('SET msg "hello world"'); $r.ReadLine()
$w.WriteLine("GET msg"); $r.ReadLine()
$c.Close()
```

Output:

```
PONG
OK
hello world
```

With `telnet` or `netcat` (if installed) you can type the same commands directly:

```
PING            ->  PONG
SET name Ada    ->  OK
GET name        ->  Ada
EXISTS name     ->  1
EXPIRE name 30  ->  1
DEL name        ->  1
```

Invalid commands, wrong argument counts, non-numeric `EXPIRE` seconds and missing keys all return an error message instead of crashing the connection.

### HTTP API

```powershell
Invoke-RestMethod http://127.0.0.1:8080/api/stats
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:8080/api/set -ContentType "application/json" -Body '{"key":"name","value":"hello world"}'
Invoke-RestMethod "http://127.0.0.1:8080/api/get?key=name"
Invoke-RestMethod http://127.0.0.1:8080/api/keys
```

Every response is JSON: `{"ok":true,"result":...}` on success or `{"ok":false,"error":"..."}` on failure. For example, `GET /api/exists?key=msg` returns:

```json
{ "ok": true, "result": true, "raw": "1" }
```

| Endpoint | Method | Purpose |
|---|---|---|
| `/api/stats` | GET | status, key count, total commands, active TCP clients, uptime, ports, data file |
| `/api/keys` | GET | all keys with value, type and remaining seconds |
| `/api/command` | POST | run a full command line, body `{"command":"SET a 1"}` |
| `/api/set` | POST | `{key, value, ttlSeconds?}` |
| `/api/get` | GET | `?key=` |
| `/api/del` | POST | `{key}` |
| `/api/exists` | GET | `?key=` |
| `/api/expire` | POST | `{key, seconds}` |

## How it works

### TCP and threads

The TCP server listens on a port and calls `accept()` in a loop. Each time a client connects, it starts a new `std::thread` for that client. That thread reads lines of text, passes each line to `CommandHandler`, and sends the reply back. Because clients have their own threads, a slow client never blocks the others. The server keeps an atomic counter of active clients, which the dashboard shows. This design is easy to understand, but it does not scale to thousands of clients (real Redis uses an event loop for that).

### Mutexes

Several threads (one per TCP client, the HTTP gateway and the expiry sweeper) touch the same `unordered_map` at the same time. Without protection that is a data race. The store therefore locks a `std::mutex` while it reads or changes the map, so only one thread uses the data at a time. Counters shared between threads (total commands, active clients) are atomic.

### Persistence

Every successful write (`SET`, `DEL`, `EXPIRE`) is appended to a text file and flushed. On startup the server reads the file from top to bottom and applies each line to rebuild the data. Replaying does not write to the file again. Expired entries are skipped, and a damaged final line (for example after a crash during a write) is skipped instead of stopping startup. The startup message reports how many keys were restored and how many lines were skipped.

### Expiry

`EXPIRE` stores an **absolute** expiry time (a timestamp), not "30 seconds from now". That is why a key with a long timeout keeps its remaining time after a restart instead of getting a fresh timeout. Expired keys disappear in two ways: when something accesses them (lazy expiry), and through a background thread that sweeps for expired keys about once per second, so unused keys are cleaned up too.

### Command parsing

A tokenizer splits a line into words and understands double quotes, so `SET msg "hello world"` has three tokens. The HTTP gateway quotes user input with a shared helper before building a command line, so values containing spaces or quotes survive the round trip.

### Known limits (by design)

- Only string values are supported
- The append-only file grows forever (no compaction/rewrite)
- One thread per client
- No authentication; the server listens on `127.0.0.1` unless you pass `--bind-all`

## Testing

From the `backend` folder, after building:

```
ctest --test-dir build -C Release --output-on-failure
powershell -ExecutionPolicy Bypass -File .\tests\run_backend_tests.ps1
```

`run_backend_tests.ps1` starts the server on free ports with a temporary data file and checks all commands, quoted values, errors, expiry (including the sweeper), five parallel clients, every HTTP endpoint with CORS headers, and persistence after a restart.

From the `frontend` folder:

```
npm run check:integration
```

This starts the real backend, calls every function of the dashboard's own API client against it, cross-checks the data over TCP, restarts the server to confirm persistence, checks the offline error, and runs `npm run build`. Add `-- --skip-build` to skip the build step.

### Tested and not tested

Tested:

- Backend script: 29 checks passed (all commands, errors, expiry, five parallel clients, all HTTP endpoints, persistence after restart), on Windows with MSVC 19.44
- Integration script: 18 checks passed, including the production build, on Windows with Node 22
- Unit tests passed through CTest in the earlier phases
- The dashboard was clicked through by hand against the live backend on Windows

Not tested:

- Linux and macOS builds. The socket code has a POSIX path, but it has never been compiled or run
- MinGW/GCC builds on Windows (only MSVC was used)
- Heavy load or a very large number of clients
- Automated browser tests. Page rendering and layout on small screens were only checked by eye
- Screenshots are not included in this repository

Note: `npm audit` reported advisories in the Vite dev server before the Vite upgrade. They affect only the local development server, not the built app or the database.

## Troubleshooting

| Problem | Fix |
|---|---|
| `cl` or `cmake` is not recognized | Open **Developer PowerShell for VS 2022** or run the `Launch-VsDevShell.ps1` line above, then retry. After installing CMake, restart the terminal |
| The old MinGW `g++ 6.3.0` is picked up | Do not use it; it lacks full C++17 and threads. Use MSVC, or a current g++ ahead of it in `PATH` |
| `mini_redis_server.exe` not found | Look in `backend\build\` and `backend\build\Release\`, or run `Get-ChildItem backend\build -Recurse -Filter mini_redis_server.exe` |
| Server exits with a "port in use" error | Another program (or an old server) holds the port. Close it, or start with `--tcp-port 6381 --http-port 8081` |
| Dashboard shows "Backend offline" | Start the backend. If you changed `--http-port`, update the proxy target in `frontend/vite.config.js` |
| Browser shows CORS errors | Use the Vite dev server (`npm run dev`) so requests go through its `/api` proxy |
| `npm install` warns about vulnerabilities | They are in development tooling. Do not run `npm audit fix --force` blindly; it can make breaking upgrades |
| PowerShell blocks scripts | Run scripts with `powershell -ExecutionPolicy Bypass -File <script>` |
| Data seems to vanish after restart | Check which `--data-file` the server printed at startup. A relative path depends on the folder you start the server from |
| `telnet` is not found on Windows | Use the PowerShell TCP client snippet above, or enable Telnet in Windows Features |

## License

Add a license of your choice (for example MIT) before publishing.
