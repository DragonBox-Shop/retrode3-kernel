# NES CHR timing audit: isolated experiment

Base kernel: 3c6237d321f12a914c4dbe0ab0f749e8911393d1
Upstream: oscartreader/oscr-firmware e5a08326dfc8fff67193f7fc5a7bc36b5282b28c
Target: Retrode 2.9.5 X1600, lx16+retrode3.dtsi.

## Findings and changes

- Ordinary upstream read_chr_byte keeps M2 high. The previous native and
  fallback NES_CHR paths clocked M2 once per byte, like mapper 45's
  explicit dumpCHR_M2. Remove those extra edges from mode 11 only.
- NES_CHR_M2 (mode 12) must use the dedicated one-pulse read primitive,
  with the existing topology and block-length guards. No silent legacy
  fallback, and no use of mode 12 for writes.
- On 2.9.5 PB7 (/RD) and PB9 (/WR) are active-low descriptors. The old
  CHR macros used logical GPIO values for /RD as though they were raw:
  /RD could remain low after a read and overlap /WR on a PPU write.
  Use the raw set_bus_bit for /RD (1 = inactive), logical gpiod for
  /WR (0 = inactive), and sample with get_half rather than read_half
  to avoid toggling the strobe inside the read.
- Release /RD and /WR before address changes, and before driving the
  PPU data lane for the limited existing CHR write operations.
  Preserve normal upstream M2-low write ordering; no new write address
  or mapper approval. Failed paths attempt to release the strobes
  and data direction before deselecting the slot.
- PRG still uses read_half and may toggle the shared PB7 /RD during
  CPU reads; whether that is needed by the adapter/level shifters and
  whether it reaches the cartridge PPU /RD is unresolved. Do not
  remove that pulse without schematic/measurement and PRG regression.

## Acceptance (all pending)

- Build only drivers/misc/retrode3/retrode3.ko against the prepared target
  kernel tree; retain original installed module and test via separate .ko.
- Capture cartridge-side M2, /ROMSEL, CPU R/W, PPU /RD, /WR,
  address and data during normal PRG/CHR and explicit pulse reads.
  Test fast and legacy address/read sampling with module parameters.
- Normal CHR: M2 stays high, /ROMSEL inactive, /WR high, one /RD
  pulse per byte; /RD high between bytes and blocks, on exit/error.
- Mode 12: one M2 low/high transition per byte. Invalid count or
  unqualified topology returns an error, never ordinary CHR fallback.
- PPU write: /RD remains high before direction output and throughout
  /WR low; /WR inactive before releasing data. Do not try on a save
  cartridge before checking with the analyzer and expendable hardware.
- Verify identical full payload CRCs on known NROM, MMC1 with CHR-ROM,
  MMC3, and a latch-based MMC2/MMC4 board if available. Mapper 45 and
  57/59/226/237/289/314/332 need their separate pulse/address-strobe
  tests; 195/253 overlay writes require specific electrical acceptance.
- Check card removal and failed transfers. Check M2 and /RD at the
  cartridge across select_slot(NULL), at 512-byte block boundaries,
  during scheduler/USB/IRQ load and between separate syscalls.
- No build, electrical measurement or new hardware CRC claimed.
  Do not merge to develop/master until tested.

## Follow-up: CPU write dispatch audit

- The OSCR HAL selects the $7000-$7003 physical register window for
  SMD133 mapper 268 submapper 2. Its existing native mock asserts those
  exact addresses, but kernel develop only qualifies $5000-$5003 and
  $6000-$6003 for short-M2 writes. The $7000 window therefore silently
  uses the old sleeping GPIO path, despite the same reset-sensitive ASIC.
- Add only these four existing NES_PRG addresses to the qualified native
  timing dispatch. ROMSEL remains inactive below $8000. This is not a
  new raw write permission, a save-write feature or a mapper approval.
  The existing short-M2 runtime A/B switch and legacy fallback remain.
- Check the WE descriptor array and reject FRAM mode at qualification.
- All legacy NES modes now reject a failed copy_from_user before
  performing any address/data/strobe sequence. Previously the copy
  error was tested after the write (except the qualified tight path).
  This prevents a write with a partially copied or invalid byte.
- Build and tests are pending. Capture M2 low/high, CPU R/W, /ROMSEL
  and data on $5000/$6000/$7000, check that /ROMSEL never asserts in
  these windows, and measure inter-syscall idle. Compare known Metal
  Storm CRC on original and experimental kernel. Test submapper 2
  separately if a real board is available. The existing mock verifies
  logical register addresses, not electrical dispatch or timing.
- Fault-injection acceptance: unreadable userspace byte returns EFAULT
  without an active write strobe, for ordinary, short and CHR paths.

## Follow-up: MMC3 outer-register timing dispatch

The existing userspace outer_mmc3_write policy emits the following
physical registers, not necessarily the literal upstream addresses:

- MRCM 196.1/196.2: $8000 command, $8002/$8004 data.
- 12: $4132; 116: $4100.
- FK23C 176: $5FF0-$5FF3.
- 49, 126, 315, 422, 534: $6800, with $6803 initialization for
  126/422/534. GN45 366: $6800/$6810/$6820/$6830.
- Remaining reviewed outer MMC3 ports are already in the tight
  allowlist ($5000-$5003, $6000-$6003, $8000/$8001/$A001).

Previously those 13 additional addresses always used legacy GPIO
timing even though the following inner register write used short M2.
Qualify only the exact existing addresses for the experimental native
timing path; no new write mode, no address or value permission, no
change to HAL SRAM protection. The kernel cannot identify the mapper,
so other authorized mode-10 writes to those addresses also change
timing on this test branch. Verify them before promoting. Do not
infer a hardware failure from dispatch alone.

Acceptance: compare CPU R/W, M2 and ROMSEL at each outer port and the
following inner write. For all ports below $8000 ROMSEL must remain
inactive. MRCM aliases must use the same waveform as $8001. Confirm
no loss of latch state at syscall boundaries and full ROM CRCs on
available MMC3/outer-MMC3 boards. Include non-MMC3 regressions at
overlapping ports. No new RAM writes; do not test with valuable
unbacked saves. Native build, waveform and CRC tests pending.

## Follow-up: explicit M2 trains and reset cleanup

Pinned OSCR write_prg_pulsem2 finishes both eight-cycle trains with
M2 high, releases ROMSEL, lowers M2, changes CPU R/W to read, raises
M2, then returns to address zero via another low/high cycle.
The old Linux path lowered M2 before releasing ROMSEL. Match the
upstream order on successful mode-17 writes only; retain M2-first
termination on failed transfers. Mode 19 has no intentional M2 pulse.

Pulse-idle cleanup now releases PPU /RD, /WR and CPU R/W before
changing address, including after a failed sample. If cleanup fails,
attempt to leave M2 low and mark the address cache dirty. Check WE
descriptors and active-low flags before entering the native path.

Logical waveform inventory (rising edges, excluding entry/exit
selection and idle establishment):
- PRG pulse read: two preparatory low/high cycles + eight sample cycles.
- CHR pulse read: two preparatory + eight sample + one release cycle.
- CHR_M2: one low/high per byte before address and /RD.
- PRG pulse write: three preparatory + two groups of eight + two
  cleanup cycles; ROMSEL deassertion precedes first cleanup falling edge.
- Address strobe: zero intentional M2 transitions during write body.
- Reset: 100 ms minimum low interval, then high, 1-2 ms recovery.
  Existing reset ioctl checks the card-detect epoch.

These are source-level counts, not measured physical signals. CE
select/deselect is a separate shared-bus operation, and its effect
on the cartridge-side M2 remains unverified. GPIO direction setup
and 250 ns nominal half-period are not AVR instruction timing.
No claim of a matched physical waveform. Validate both normal
and error exits with a logic analyzer. Kernel develop is the user
requested test branch; master remains unchanged.

## Follow-up: plain transfer boundaries and presence

DTS rev 2.9.5 has separate PB24 NES CE and PC26 M2. select_slot()
toggles CE each syscall, not M2 directly. The PCB/plugin electrical
effect of CE and other shared pins during deselection is not proven.
Do not hold the slot lock across userspace calls: other slot and
controller operations use the common bus.

Plain NES PRG/CHR reads previously returned with the last ROMSEL
state unchanged. Establish read idle before deselection: release
PPU strobes and CPU R/W, deassert ROMSEL at the existing address,
data input, M2 high. Apply on successful read and error; plain
write error uses same helper. No extra deliberate M2 edge and
no relocation to address zero on every read. This adds per-call
GPIO overhead and may affect address/ROMSEL-sensitive boards:
verify CRC and throughput. Preserve existing successful write
and explicit pulse/reset sequencing.

Every scoped NES read/write and reset now checks physical detect
and the open handle's detect epoch. A changed epoch or absent
cartridge returns ENODEV, including after an otherwise successful
transfer. Existing detector polls at 50 ms; it cannot detect every
brief removal/reinsert or prevent a transfer already in progress.
An initial delayed poll can invalidate an early open safely.
Userland must close/reopen after removal. No change to other slots.
No real-time hotplug guarantee. Native build and hardware tests
pending; verify removal, reinsert, regular CRC, USB/controller load
and probe/dump throughput. Master unchanged.
