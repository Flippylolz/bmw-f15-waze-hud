# Verify an EngineCodes menu offline

[Command source](../tools/menu_replay.cpp) · [Native host](NATIVE_HOST.md) · [Menu routing](IDRIVE.md#routing) · [Synthetic checks](../tests/menu_replay.py)

This desktop check tests how the read-only menu handles one [iDriveDeck text export](NATIVE_HOST.md#read-an-existing-idrivedeck-export). It does not scan a car, diagnose a fault or change fault memory. No vehicle connection or app registration is needed.

## Run locally

Build the command and try a five-row synthetic report.

```sh
make build/menu_replay
python3 -I -B - <<'PY' | build/menu_replay
print("Engine: 5 codes")
for row in range(5):
    print(f"{0xDA0000 + row:06X}  status 08")
PY
```

A matching transcript produces one line.

```text
menu=verified source=imported scope=complete rows=5 pages=2 wrap=verified reads=1
```

For a private export, keep the original file outside the checkout. Set the shell variable `private_report` to its local path, then redirect standard input.

```sh
build/menu_replay < "$private_report"
```

The program accepts no arguments or interactive terminal input. Supply a single plain-text report of at most 8,192 bytes and finish the stream. It keeps the input and model text in process memory. Only the aggregate summary or a fixed error message is emitted. It has no network provider, persistence callback, output file or recovery log. Counts can still disclose information about a report, so keep the summary private as needed.

## Interpret the result

| Field | Meaning |
| --- | --- |
| `menu=verified` | All expected text models, screen transitions and read-only checks matched. This says nothing about a physical display or the current vehicle. |
| `scope=complete` | The decoder accepted all declared rows within its supported scope. |
| `scope=partial` | The export has limited scope, fewer rows than declared, a truncation marker or more than 32 rows. Only the retained rows were checked. This can include zero rows. |
| `scope=empty` | The export explicitly reports zero rows without a partial indication. An empty input stream is invalid. No result establishes that fault memory was cleared. |
| `rows` and `pages` | The number of retained rows and distinct four-row screens. An empty report still renders one blank screen. |
| `wrap` | For multiple pages the command checks that Next returns to the first page. For one screen it checks that Next is disabled. |
| `reads=1` | One read of the imported data by the local menu. Navigation and rendering must not read the source again. |

The command decodes the text with `f15_decode_deck`, preserves the imported flag and gives the copy local session and revision numbers. It uses `libf15_host.a` to enter Engine Fault Codes, trigger Read and page through the results. It independently checks the header, code labels, status priority and blank detail fields against the decoded input. Missing, extra or duplicated model updates fail verification. No change or clear callback is supplied.

Exit 0 means the menu matched, including for partial or empty input. Exit 2 indicates unsupported input, a read failure or incorrect invocation. Exit 1 indicates a menu mismatch or failed output. Discard output on a nonzero exit.

Run the black-box tests with `python3 -I -B tests/menu_replay.py build`. They generate all fixtures in memory, cover every retained row count from 0 to 32, and check partial, invalid and oversized reports, terminal rejection and broken streams.
