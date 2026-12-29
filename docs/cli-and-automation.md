# CLI and automation

**English** | [日本語](cli-and-automation.ja.md)

How to start ToriGraph from the command line and how other programs connect to it. For people who build batch jobs or connect from something other than Python. If you only use Python, [Python SDK](../python/README.en.md) is enough.

[← Documentation](README.md) · [Python SDK](../python/README.en.md) · [Python API reference](../python/API.md) · [Settings cheat sheet](cheatsheet.md)

- [1. Common uses](#1-common-uses)
- [2. Launch options](#2-launch-options)
- [3. Exit codes](#3-exit-codes)
- [4. Environment variables](#4-environment-variables)
- [5. Connections](#5-connections)

## 1. Common uses

```powershell
# run a Python script without a window
ToriGraph.exe --headless --run-python batch.py D:\measured\data.csv

# start in English and open a file
ToriGraph.exe --lang=en experiment.sciprj

# start without a window and write the address to a file
ToriGraph.exe --headless --rpc-port-file endpoint.txt
```

In a script started with `--run-python`, `tg.connect()` is all you need:

```text
import torigraph as tg
app = tg.connect()
```

The script runs in **its own folder**, not in the folder where you typed the command. A relative name such as `data.csv` or `fig.png` is therefore looked up, or written, next to the script. Give full paths for files in other folders.

## 2. Launch options

`ToriGraph.exe [options] [file]`

| Option | What it does |
|---|---|
| `-l=XX`, `--lang=XX` | language (`ja`, `en`) |
| `--ui-style <name>` | interface: `gui_1_0_0` (default) or `torigraph` (ribbon); `--ui-style=<name>` also works |
| `--headless` | start without a window and accept connections; settings are not saved |
| `--run-python <script> [args]` | run a Python script; what follows the script name is passed to the script (see the note below) |
| `--rpc-pipe <name>` | accept connections on a named pipe |
| `--rpc-port <number>` | accept connections on TCP (`127.0.0.1` only); 0 uses a free port |
| `--rpc-port-file <path>` | write the address (`pipe://...` or `tcp://...`) to a file; on its own it selects TCP |
| `-x`, `--execute` | run the file given after it as a script: a `.py` file like `--run-python`, any other file as a muParser script |
| `-m`, `--manual` | open the Quick Guide |
| `-v`, `--version` | show the version and exit |
| `-h`, `--help` | show the usage and exit |
| `-a`, `--about` | show version and copyright and exit |
| `--` | stop reading options here |

- `--headless` and `--rpc-*` are options of ToriGraph even after the script name. To pass such a name to your script, write it after `--`.
- With only `--headless` or `--run-python`, a named pipe is used.
- With `--headless -x`, a muParser script that fails ends ToriGraph with code `1`. After a script that succeeds, ToriGraph keeps running and accepts connections.

These files can be opened: `.sciprj`, `.sciprj.gz`, `.qti`, `.opju`, `.opj`, `.xlsx`, `.xlsm`, `.py` and text data.
`-Embedding` is used by PowerPoint and Word.

## 3. Exit codes

| Code | Meaning |
|---|---|
| `0` | finished normally |
| `2` | the value of an option is missing or not valid, or the connection could not be opened (for example, the port or the pipe name is in use). With `--headless` also: an unknown option, or a file that could not be opened. The reason is written to standard error, and no script is run |
| other | with `--headless --run-python`, the exit code of the script (`1` if it could not start or crashed) |

## 4. Environment variables

The common ones are in the [cheat sheet](cheatsheet.md#10-environment-variables). These are used for automation:

| Variable | Meaning |
|---|---|
| `TORIGRAPH_RPC_ENDPOINT` | address for `tg.connect()`; set for you with `--run-python` |
| `TORIGRAPH_RPC_TOKEN` | token for TCP connections; set for you with `--run-python` |
| `TORIGRAPH_EXE` | the program that `tg.launch()` and `tg.connect_or_launch()` start |
| `TORIGRAPH_PYTHON_EXECUTABLE` | the Python for `--run-python` and the console |
| `TORIGRAPH_SETTINGS_INI` | keep the settings in this file, so that your normal settings are not touched |

## 5. Connections

A normally started ToriGraph does not accept connections. It does so only with `--headless`, `--rpc-*` or `--run-python`, or while the Python console in the app is open.

| | Named pipe (default) | TCP |
|---|---|---|
| Address | `pipe://<name>` | `tcp://127.0.0.1:<port>` |
| Who can connect | only the same Windows user | only programs on the same PC that know the token |
| Authentication | none needed | send `rpc.auth` first |

**The TCP token** is looked for in this order:

1. `tg.connect(..., token="...")`
2. `?token=...` at the end of the address
3. the environment variable `TORIGRAPH_RPC_TOKEN`
4. the file `%LOCALAPPDATA%\ToriGraph\rpc\tcp_<port>.token`, which ToriGraph writes

**From other languages**, send JSON-RPC 2.0 messages in UTF-8, one per line. A request can be up to 64 MiB. A response can be larger.

```json
{"jsonrpc":"2.0","id":0,"method":"rpc.auth","params":{"token":"..."}}
{"jsonrpc":"2.0","id":1,"method":"app.describe_api","params":{"method":"plot.xy"}}
```

`app.supported_methods` lists the methods and `app.describe_api` their arguments; `aliases` are other names that are accepted. The names are also in the [Python API reference](../python/API.md).

**In the result**, look at these fields:

| Field | Meaning |
|---|---|
| `ok` | `false` if there is no result. The reason is in `error` or in a field such as `message`, `notice` or `convergence_message` |
| `param_warnings` | arguments that ToriGraph does not know. They were ignored, and the call was carried out |

A wrong value gives a JSON-RPC error instead of a result. Each request is one undo step; `app.batch` makes one per command.
