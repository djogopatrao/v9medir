# V9990 hardware findings

What V9MEDIR measured on real hardware, and where it differs from the
openMSX emulator. Each finding has the numbers, what they mean, and what to
do about them in programs and in emulators.

The raw results are in [`resultados/`](resultados/); the line format is
explained in the [README](README.md#o-que-cada-linha-diz) (in Portuguese).

## Test setup

| | |
|---|---|
| Machine | Panasonic FS-A1ST (MSX turbo R), unmodified |
| V9990 cartridge | TRH9000 |
| Storage | Nextor on a memory card |
| Program | V9MEDIR 1.2-79b8d01 |
| Date | 2026-12-10 |
| Emulator for comparison | openMSX 22.0-345 (master) with [PR #2298](https://github.com/openMSX/openMSX/pull/2298), FS-A1ST with `-ext gfx9000` |

PR #2298 by Ricardo Bittencourt (ricbit) adds V9990 command timings that
were measured on hardware and depend on the beam position. All results
below were taken in P1 mode. Times come from the turbo R system timer
(3.911 µs per tick), so they are ±4 µs.

Only one machine and one cartridge have been measured so far. If you have
other hardware, please [send your results](README.md#como-mandar-o-resultado).

## Summary

| # | Finding | Hardware | openMSX + PR #2298 |
|---|---|---|---|
| 1 | BMLL with the low byte of the count equal to 0 | **copies 256 extra bytes** | copies the requested count (adds only the time) |
| 2 | CPU writes to VRAM (P#0): lost bytes | none | none |
| 3 | CPU writes to VRAM during active display | slower, much slower with sprites | no slowdown |
| 4 | Blitter command timing (LMMM, LMMV, BMLL) | matches the emulator within ±4 µs | — |
| 5 | Last line where the line interrupt fires | 229 | 229 |
| 6 | Palette writes and "snow" | snow during the image and at the start of vertical retrace; none from line 226 on | not comparable (scripted answers) |
| 7 | `_WRITE` from a buffer in page 1 under Nextor | **the MSX froze** | froze as well (Sunrise IDE + Nextor 2.1.1) |

## 1. BMLL copies 256 extra bytes when the low byte of the count is 0

**What happens.** When a BMLL is started with the low byte of the count
equal to 0 (R#40 = 0), the V9990 copies **count + 256** bytes. It also takes
the time of count + 256 bytes. With any other low byte, it copies exactly
the count.

**Data.** BMLL in P1 with the display off. The destination was filled with a
marker byte and read back after the copy. `extra` counts changed bytes after
the end of the destination, separately for each VRAM half: BMLL addresses
alternate between the two halves. With write mask FFFF:

| count | copied (low half) | extra (low half) | copied (high half) | extra (high half) | time |
|---:|---:|---:|---:|---:|---:|
| 255 | 128/128 | 0 | 127/127 | 0 | 117 µs |
| 256 | 128/128 | **128** | 128/128 | **128** | 222 µs |
| 257 | 129/129 | 0 | 128/128 | 0 | 113 µs |
| 512 | 256/256 | **128** | 256/256 | **128** | 328 µs |
| 1023 | 512/512 | 0 | 511/511 | 0 | 438 µs |
| 1024 | 512/512 | **128** | 512/512 | **128** | 543 µs |

The 128 extra bytes in each half are the 256 extra BMLL addresses. The times
fit count + 256: 256 bytes take about as long as 512 should, and 1024 bytes
take what 1280 should. The write mask still applies to the extra bytes: with
mask FF00 or 00FF, only the unmasked half changes.

The emulator column is the one PR #2298 already guessed: its comment says the
extra time was measured but "whether those bytes are also copied was not
measured". They are.

**Impact.** Any BMLL with a count that is a multiple of 256 writes 256 bytes
past its destination. In our MSX game port, BMLL copies of name-table rows
(count = rows × 256) wrote one extra row. When the destination ended at the
top of VRAM, the address wrapped around and the extra row zeroed the first
pixel row of 31 background patterns, which cover almost half of the
terrain. This never showed in the emulator.

**Workaround for programs.** Never start a BMLL with a count whose low byte
is 0. Split the copy, or change the count by one. If the copy writes only one
VRAM half through a write mask, as in P1 name-table copies (even start
address, mask FF00), count + 1 is safe: the one extra address falls in the
masked half and is not written. V9MEDIR measured exactly this case
(count 257, mask FF00) and found nothing written past the destination.

**For emulators.** Copy the 256 extra bytes. We tested this change in
openMSX: with it, V9MEDIR's BMLL results in openMSX match the hardware line
for line.

## 2. No lost bytes on fast CPU writes

**What happens.** The V9990 accepted every byte written through P#0, even at
the fastest rate the R800 can produce.

**Data.** For each case, 1024 bytes were written during active display (from
line 10), or 256 bytes at the start of vertical retrace, 4 times. Then they
were read back with the display off. Cases covered:

- CPU: R800 and Z80 (3.58 MHz);
- V9990 load: idle, 125 sprites, and 125 sprites plus an LMMV running;
- loop: back-to-back OUTI; a typical tile loop (`LD A,(HL)` / `OUT` /
  `INC HL`); the same loop with 2 NOPs, or 2 or 4 `EX (SP),HL`, after each
  OUT.

Every case had 0 errors. The fastest was R800 OUTI in vertical retrace, at
1890 ns per byte.

**Impact.** Wait states between OUTs to P#0 are not needed for correctness,
at least on this hardware.

## 3. CPU writes are slower during active display, especially with sprites

**What happens.** During active display, the V9990 makes the CPU wait on P#0
writes. This happens even with nothing else going on, and it is much worse
with sprites on. The wait disappears in vertical retrace. openMSX does not
slow down the CPU.

**Data** (ns per byte, best of 4 bursts):

| CPU, loop | Display | Hardware | openMSX | Ratio |
|---|---|---:|---:|---:|
| R800, OUTI | active, no sprites | 2184 | 1962 | ×1.11 |
| R800, OUTI | active, 125 sprites | 2802 | 1962 | **×1.43** |
| R800, tile loop | active, 125 sprites | 3616 | 2562 | ×1.41 |
| R800, tile loop + 2 `EX (SP),HL` | active, 125 sprites | 5316 | 4796 | ×1.11 |
| R800, OUTI | vertical retrace | 1890 | 1984 | ×0.95 |
| Z80, OUTI | active, no sprites | 5388 | 5388 | ×1.00 |
| Z80, OUTI | active, 125 sprites | 6014 | 5388 | ×1.12 |
| Z80, tile loop | active, 125 sprites | 9624 | 9567 | ×1.01 |

Adding an LMMV running in the background did not change these numbers. The
slower the loop, the smaller the difference: a Z80 tile loop is barely
affected. In vertical retrace the R800 is about 5% faster on hardware than in
openMSX, for every loop.

**Impact.** On a turbo R, VRAM uploads during active display with many
sprites take up to 43% longer than the emulator shows. Do large uploads in
vertical retrace. When estimating frame budgets, do not trust the emulator
for R800 code that writes to VRAM during the image.

## 4. Blitter timing matches PR #2298

LMMM (16×16 and 256×4), LMMV (256×4) and BMLL (255 to 1024 bytes) were timed
in five conditions: display off, active display with and without sprites,
and vertical retrace with and without sprites. All 40 results match openMSX
with PR #2298 within the timer resolution (±4 µs).

For example, LMMM 256×4 takes 434 µs with the display off, 1220 µs during
active display, 2616 µs during active display with 125 sprites, and 438 µs in
vertical retrace. Over a large copy, the retrace is 3 to 6 times faster than
active display.

## 5. The line interrupt fires up to line 229

With the line interrupt set to lines 220 to 240, the flag was set for 220
to 229 and never for 230 to 240. This is the same in openMSX.

## 6. Palette snow

The palette was rewritten every frame (with the same colors), in five places.
A person watched for flickering dots ("snow") and answered yes or no:

| Where the palette was written | Snow |
|---|---|
| Line 100 (middle of the image), the control | yes |
| Start of vertical retrace (VR flag, bottom border) | **yes** |
| Line interrupt at line 226 | no |
| Line interrupt at line 229 | no |
| 16 lines after VR | no |

The VR flag rises while the bottom border is still being drawn, so palette
writes right at VR still cause snow. Lines 226 to 229 are inside the
invisible part of the retrace and are safe. This agrees with ricbit's
measurements, which found the invisible window at lines 226 to 247.

## 7. A program-side pitfall: `_WRITE` from page 1 under Nextor

Not a V9990 finding, but it cost us two hardware runs, so it is worth
knowing.

V9MEDIR 1.0 and 1.1 froze while saving their results with the MSX-DOS 2
`_WRITE` call (49h). The text buffer was at 3000h–7000h. The freeze came as
soon as the data to write reached past 4000h, into page 1.

- It froze on the FS-A1ST with Nextor on a memory card.
- It also froze in openMSX with a Sunrise IDE and Nextor 2.1.1. There, the
  CPU ended up looping on `RST 38h` with page 0 switched to an empty slot.
- It did not freeze with the turbo R's built-in MSX-DOS 2 and a floppy disk.

Version 1.2 copies the text, 256 bytes at a time, to a buffer on the stack
(page 3) before each `_WRITE`. With that change it saves correctly both on
the FS-A1ST and in openMSX with Nextor.

**Workaround.** Under Nextor, do not pass a buffer in page 1 (4000h–7FFFh)
to `_WRITE`. Copy the data to page 2 or 3 first.

## Credits

The timing model these results are compared against, the palette snow
measurements and the documentation of the V9990's undocumented behavior are
the work of Ricardo Bittencourt (ricbit):
[PR #2298](https://github.com/openMSX/openMSX/pull/2298) and
[V9990 undocumented](http://www.ilafox.com.br/ricbit/V9990_undocumented.html).
