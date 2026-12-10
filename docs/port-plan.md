# Port plan: Auto, save/load and emulate

Status: in progress. Goal: make the app usable on its own as a handheld
Proxmark, with the Proxmark3 client's `auto` search, saving and loading tags,
and emulating them, all from the Flipper.

## Decisions

- **Saved files stay in the app's own folder** (`APP_DATA_PATH`), not the
  Flipper's shared `/ext/lfrfid` and `/ext/nfc`. The existing `.pm5tag`
  FlipperFormat record under `tag-reads/` is the foundation to extend.
- **MIFARE Classic: default-key dump only** for now (phase 5). Key recovery
  (darkside/nested) stays a later stretch goal.
- **iCLASS and MIFARE come first.** They are HF, so HF is brought ahead of LF
  in the phase order below.

## What the Proxmark3 client does

`auto` (`client/src/cmdmain.c`, `CmdAuto`) is a client-side routine, not a
device command. It runs:

1. `lf search` (`client/src/cmdlf.c`, `CmdLFfind`): reads about 30,000 LF
   samples, then runs about 40 demodulators over them on the computer
   (Electra, EM410x, Destron, HID, Gallagher, Indala, AWID, Paradox, Viking
   and others). It also runs a few device-side reads: Hitag/Paxton, EM4x50,
   Motorola and COTAG.
2. `hf search -v` (`client/src/cmdhf.c`, `CmdHFSearch`): tries each HF family
   in turn. ThinFilm, Topaz, LTO-CM, ISO 14443-A, LEGIC, TEXKOM, Fuji/Xerox,
   ISO 14443-B, ISO 15693, iCLASS, FeliCa and others. Each check sends device
   commands and interprets the reply on the computer.
3. For a MIFARE Classic card, `hf mf autopwn -f mfc_default_keys`.
4. If nothing was found, `lf search -u` for unknown LF tags.

So a port moves the interpreting into the FAP. The radio work is already in
the PM5 firmware: `lib/proxmark5_driver/pm3_cmd.h` defines the read and
simulate commands for every family above, including `CMD_LF_SIMULATE`,
`CMD_LF_FSK_SIMULATE`, `CMD_LF_ASK_SIMULATE`, `CMD_LF_PSK_SIMULATE`,
`CMD_LF_HID_SIMULATE`, `CMD_LF_HITAG_SIMULATE`, `CMD_LF_EM4X50_SIM`,
`CMD_HF_ISO14443A_SIMULATE`, `CMD_HF_MIFARE_EML_MEMSET`,
`CMD_HF_MIFARE_SIMULATE`, `CMD_HF_ISO15693_SIMULATE`,
`CMD_HF_ICLASS_SIMULATE`, `CMD_HF_LEGIC_SIMULATE` and
`CMD_HF_FELICA_SIMULATE`. The app uses about 20 commands today, none of them
simulate commands.

## Design decisions

### LF decoding: the Flipper's own decoders first

`readers/em4100.c` already feeds PM5 samples, as pulses, into the Flipper's
`lfrfid_protocols` decoders, restricted to the three EM4100 variants. Offering
the decoder all of the Flipper's LF protocols covers most access fobs in one
step. The decoders take a stream of pulses, so they need little RAM.

The Proxmark3's `common/lfdemod.c` is portable C under the same licence
(GPL-3.0-or-later). It can be compiled in later for protocols the Flipper
lacks. Its per-protocol wrappers in the client (`cmdlf*.c`) work on the
client's graph buffer and print as they go, so each one needs porting.

### Save and load in the Flipper's formats where they exist

- LF tags: `.rfid` in `/ext/lfrfid`, as the EM4100 reader does today.
- HF tags: `.nfc` in `/ext/nfc`.

Saved tags then open in the Flipper's built-in RFID and NFC apps, and tags
read by those apps can be emulated through the PM5. Where the Flipper has no
format (iCLASS, LEGIC, and dumps it can't hold), save Proxmark3 JSON dumps,
which also open in the Proxmark3 client.

Existing saved reads (`APP_DATA_PATH("tag-reads")`, `captures`,
`hf-captures`) must keep opening.

### Emulate through the PM5

- LF: build the bitstream on the Flipper and upload it with
  `CMD_LF_UPLOAD_SIM_SAMPLES`, or use the FSK/ASK/PSK/HID simulate commands
  where they fit.
- MIFARE Classic and Ultralight: load the dump into PM5 emulator memory with
  `CMD_HF_MIFARE_EML_MEMSET`, then start simulation.
- Emulation runs until Back, which sends the existing `CMD_BREAK_LOOP`.

### Load protocol support on demand

A FAP's code is loaded into the Flipper's RAM, and the app already competes
for that RAM with its sample buffers (LF capture drops to 8,192 samples when
memory is short). Each protocol family should be a plugin, loaded through the
Flipper's plugin mechanism the way its NFC app loads card parsers, so only
the family in use takes memory. The FAP is about 46 KB zipped today.

## Phases

Reordered so iCLASS and MIFARE (both HF) come first.

1. **Foundation.** Extend the `.pm5tag` record (and its save/load) to carry a
   variable-size dump by pointer + length, and the new HF types. *(done:
   `SavedTagIclass` and `SavedTagMifareClassic` with an owned `dump`, plus
   `saved_tag_read_free`, in `pages/saved_tag_read.{c,h}`; existing files stay
   loadable. Host tests now run in CI.)* Still to do: a Saved list that shows
   the new types' own icons, and reopening a dump into Emulate.
2. **HF identify.** ISO 14443-A card typing from ATQA/SAK/ATS, shown on the
   HF 14a read screen. *(done: `readers/hf14a_type.c`,
   `tests/hf14a_type_test.py`, wired into `read_hf14a_page.c`.)* iCLASS
   presence + CSN via `CMD_HF_ICLASS_READER` *(done: `readers/iclass.c`, the
   "iCLASS Reader" entry, saved as `SavedTagIclass`; confirmed on hardware,
   CSN + config read on the first try. Now also reads the public header
   (e-purse + AIA) and saves it as a 48-byte dump, and attempts a full dump
   with the default key via `CMD_HF_ICLASS_DUMP`, falling back to the public
   header when the card is keyed differently. Confirmed on hardware: a 2K card
   dumped all 32 blocks on the default key, saved and reopened. Decodes the
   PACS credential (FC/CN) from block 7: a bundled DES/3DES
   (`readers/des.c`, FIPS-tested) decrypts it with a user-supplied
   `iclass_decryptionkey.bin`, and `readers/wiegand.c` reads the FC/CN for
   H10301/H10306/H10304. The key file is never bundled. Confirmed on
   hardware: a 3DES-encrypted card decoded to H10301 FC 203 CN 27482)*.
3. **Auto.** One button that runs the HF checks, then the LF checks, and shows
   the first match with Save and Emulate. HF: 14a (typed), iCLASS, then ISO
   15693, 14443-B, LEGIC, FeliCa. LF: one capture against all of the Flipper's
   LF decoders *(done as the "LF Search" reader, `readers/lf_auto.c`)*, then
   Hitag2, T5577, EM4x50.
4. **Emulate.** iCLASS from a dump *(done: load the card image into PM5
   emulator memory with `CMD_HF_ICLASS_EML_MEMSET`, run full simulation with
   `CMD_HF_ICLASS_SIMULATE`, stop with `CMD_BREAK_LOOP`; the "Emulate" button on
   the reader result screen. Untested on hardware: needs a reader to present
   to)*. Then ISO 14443-A UID, MIFARE Classic/Ultralight from a dump
   (`CMD_HF_MIFARE_EML_MEMSET` + `CMD_HF_MIFARE_SIMULATE`), then LF (EM4100,
   HID, Indala and the rest).
5. **Full dumps.** MIFARE Classic *(done: `readers/mifare.c`, the "MIFARE
   Classic" reader selects the card, reads every block with the default key
   (A then B) via `CMD_HF_MIFARE_READBL`, shows UID/type/blocks-read and saves
   as `SavedTagMifareClassic`)*. Still to do: MIFARE emulate
   (`CMD_HF_MIFARE_EML_MEMSET` + `CMD_HF_MIFARE_SIMULATE`), and iCLASS and
   Ultralight/NTAG dumps.
6. **Stretch.** MIFARE key recovery (darkside, nested). More Proxmark3-only LF
   protocols through `lfdemod.c`. The `lf search -u` scan for unknown tags.
   The plugin loader, if per-protocol RAM becomes the limit.

Out of scope: hardnested key recovery, which needs more processing power and
memory than a Flipper has, and anything that needs the Proxmark3 client's
scripting.

## Testing

Each phase adds host tests in the style of `tests/`: production code compiled
against stubs, with simulated PM5 replies and synthetic samples. The tests
currently run only by hand. Add them to CI as part of phase 1.

## Open questions

1. MIFARE Classic: is a default-key dump enough for the first release
   (phase 5), or is key recovery (phase 6) needed?
2. Should saved files go in the Flipper's shared `/ext/lfrfid` and `/ext/nfc`
   folders, or stay in the app's own folder?
3. Which tag types matter most? That sets the order within phases 2 to 4.
