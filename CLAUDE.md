# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A Flipper Zero external app (FAP, appid `proxmark5`, entry point `fmps_cxt_app`) that drives a Proxmark5 over the PM5's CEP (Type-C extend) port. The Flipper is host; the PM5 runs Proxmark3 (Iceman) firmware, so commands and replies use the PM3 NG/OLD packet format (`lib/proxmark5_driver/pm3_cmd.h`).

## Commands

Build and lint use [uFBT](https://github.com/flipperdevices/flipperzero-ufbt):

- `ufbt` — build the FAP into `dist/`
- `ufbt launch` — build, install and run on a USB-connected Flipper
- `ufbt lint` / `ufbt format` — clang-format check / fix (release CI fails on lint)
- `ufbt update --channel=dev` (or `release`) — switch SDK; CI builds against OFW, Momentum and Unleashed (release and dev each), so avoid APIs missing from any of them

Host tests are standalone Python scripts that compile C with `$CC` (default `cc`) and run it; no Flipper needed. Run each individually (they are not in CI):

- `python3 tests/reply_order_test.py`
- `python3 tests/lf_readers_test.py`
- `python3 tests/hf14a_reconnect_test.py [--source path]`
- `python3 tests/hitag2_uid_test.py [--source path]`

`--source` substitutes an alternate page source, used as a negative control (a broken copy should make the test fail).

**The tests slice production code by text markers.** They extract function bodies from `pages/read_hf14a_page.c`, `pages/read_hitag2_page.c`, `readers/bigbuf.c` and `proxmark5_frame.c` using `source.index("static int read_hf14a_test(")`, the next function's signature, `#define HITAG2_UID_ATTEMPTS`, etc., then compile them against stubs with `-Wall -Wextra -Werror`. Renaming, reordering or re-signaturing those functions/defines breaks the tests; update the markers in the test script alongside. `lf_readers_test.py` `#include`s `readers/*.c` whole.

## Architecture

**Transport layers (`lib/proxmark5_driver/`, built as a private lib in `application.fam`):**
- `proxmark5_com.c` — owns GPIO (PC3 drives the CC line so the Flipper is host), the UART handshake (`"iamf0rupm5"`), and an SPI RX thread. Every SPI frame is preceded by a 500-byte `0x55` sync preamble that must match `armsrc/pm5_cep.c` in the PM5 firmware. Large replies (bigbuf downloads) need `proxmark5_com_prepare_large_reply()` to allocate a DMA buffer first.
- `proxmark5_frame.c` — parses NG/OLD packets, queues replies, captures debug-print lines, and exposes PM3-client-style `SendCommandNG/OLD/MIX` and `WaitForResponseTimeout`. Replies are matched to their request by command id; stale late replies must be discarded (see `reply_order_test.py`).
- **Link ownership:** a worker must wrap its whole operation in `proxmark5_frame_begin_operation(&cancel)` … `proxmark5_frame_end_operation()`. Only one operation owns the link at a time; a cancel flag lets the UI abort waits.
- `proxmark5_alloc.h` — `proxmark5_try_alloc()` checks the largest free heap block before `malloc`, because Flipper `malloc` crashes on failure. Use it for any large buffer (e.g. LF capture falls back from 16384 to 8192 samples on low RAM).

**App shell (`fmps_cxt.c` / `fmps_cxt.h`):** one `ViewDispatcher` with every page registered under a `Proxmark5ViewId`. Menus send `Operate*` custom events (defined in `pages/operate_page.h`); `fmps_cxt_custom_event_callback` switches views and calls each page's `*_start`. A 50 ms dispatcher tick calls every page's `*_tick`. Back navigation is wired with `view_set_previous_callback` per view.

**Pages (`pages/`):** each page exposes `create / start / tick / stop / stop_worker / free / get_view`. Real work runs on a `FuriThread` worker; the view model is updated via `with_view_model`. Adding a page means: a view id in `fmps_cxt.h`, alloc+register+previous-callback in `proxmark5_app_alloc`, a tick call, a custom event case, and teardown in `proxmark5_app_free`. Teardown order matters: **all `*_stop_worker` calls run before any view is removed/freed**, and workers are joined unconditionally (see comment in `main_page_stop_worker`) to avoid lockups on exit.

**Readers (`readers/`):** protocol logic separate from UI. `simple_readers.c` is a table of `SimpleReader` descriptors (EM4100, T5577) rendered generically by `simple_reader_page.c` and dispatched via `OperateSimpleReaderFirst + index`; add a simple LF reader by adding a descriptor there. `bigbuf.c` downloads PM5 BigBuf sample ranges; `lf_capture.c` / `hf_waveform.c` feed `waveform_page.c`, which saves `.pm3` files compatible with the Proxmark3 client.

Saved files live under `/ext/apps_data/proxmark5/` (EM4100 keys go to the Flipper's lfrfid folder). The appid is permanent: changing it orphans users' saved files.

## Release and catalog constraints

See `docs/releasing.md`. Key points:
- A release tag `vX.Y[-suffix]` must match `fap_version` in `application.fam`, and `docs/changelog.md` must have a `vX.Y:` entry. `fap_version` must increase for every catalog submission.
- `README.md` is the Flipper catalog store description and `docs/changelog.md` its changelog: only H1/H2 headings, bold/italic, lists and links — no code blocks, images, HTML or H3+.
- `fap_description` in `application.fam` matches the catalog `short_description`.
- Screenshots in `screenshots/` must be unedited qFlipper captures (128x64 at 4x/8x); `ss0.png` is the preview.
