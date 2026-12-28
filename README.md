# CMP 50HX (TU102) — Display Output Bring-Up

**First public display output on an NVIDIA CMP 50HX (TU102, `10de:1e09`).**

## Status (2026-12-28)

- ✅ **HDMI (J6) is working right now: 2560×1440 @ 144 Hz** on Titan Army KG277R, driven by the CMP 50HX (TU102), with the original SPI VBIOS intact.
- 🚧 **Work in progress: DisplayPort (J3 / DP 1.4)** — the next goal is **2K 245 Hz** (KG277R overclock mode). This requires populating the J3 DP connector and its DP BOM, plus the IFPE PHY bias resistor **R1368 (1 kΩ, `IFPEF_RSET`)**. J6 HDMI already gives a working interim 2K 144 Hz output while DP is being developed.

This repository documents how a display-less CMP 50HX mining card was made to output **2560×1440 @ 144 Hz over HDMI** on a **Titan Army KG277R** monitor, **without reflashing the SPI VBIOS and without patching `nvlddmkm.sys`**.

The final working path is a combination of:

1. **Hardware:** populate the PG150 HDMI output (J6) and add the missing PHY bias resistor **R1365 (1 kΩ, `IFPC_RSET`)**.
2. **UEFI:** **HS51** — a 7-gate PDISP/PMGR/DispPLL/UPHY bring-up payload.
3. **Windows driver:** a **software VBIOS override** (`vbios` registry payload, 0x50400 bytes) + official RM display keys.
4. **Post-boot lock:** a volatile **Step-5B replay** from Windows (because full GSP-RM resets `0xE8C0/0xE8D0` during driver init) and a one-register **UPHY HDMI switch**.

> The SPI flash still contains the **original CMP 50HX VBIOS**. No fuse was burned. Everything is reversible.

---

## Tested hardware

| Item | Value |
|---|---|
| GPU | NVIDIA CMP 50HX, TU102, PCI `10de:1e09`, 10 GiB GDDR6 320-bit |
| Active SMs | 56 (28 TPC; 8 TPC / 16 SM defective in fuses) |
| Board | PG150-based CMP |
| Monitor | Titan Army KG277R, 27" 2560×1440, native 200 Hz, OC 245 Hz, HDMI 2.0b + DP 1.4 |
| Driver | 621.47 / `32.0.16.2147` (device-ID-patched for CMP; no display patches) |
| Result | **2560×1440 @ 144 Hz over HDMI (J6)**; PCIe Gen2 x16; FP32 ~13.3 TFLOPS, Tensor FP16 ~212.6 TFLOPS |

---

## Why the CMP 50HX has no display by default

On this card:

- `NV_FUSE_STATUS_OPT_DISPLAY` (`0x21C04`) reads `1` at power-on; the display engine is floor-swept from the VBIOS point of view.
- The original CMP VBIOS is displayless: `DCB count=0`, `Connector count=0`, display GPIO functions `0xFF`, BIT display pointers null.
- The GPU is physically a TU102 with working PDISP/SOR/HEAD hardware. HS48/HS51 clear the volatile fuse shadows (`0x21C04/0x21C08/0x2137C/0x21804 → 0`), wake PDISP (`PMC_ENABLE bit30`) and make `0x610000 = 0xC5700400`.
- The driver also needs valid display tables; these are supplied through the `vbios` registry override, not SPI.

---

## Hardware modifications (J6 HDMI)

Schematic reference: PG150 (`boardview2080ti/PG150C03.cad`). J6 is HDMI on **IFPC link A** (GPU `IFPC_TXC/TXD0/1/2` → `C2080–C2087` → `R1591–R1598` / `R1621–R1628` → J6). J3 is DP on **IFPE link A** (not populated in this milestone).

### Critical: R1365 — missing PHY bias resistor

The CMP PCB leaves **R1365 (`IFPC_RSET`, G1.BK27 ↔ GND, 1.00 kΩ 0402, bottom side)** unpopulated. Without it the IFPC TMDS/DP PHY receives no bias current and **no TMDS output is possible**, even when SOR1/HEAD0/HDMI registers look completely correct.

- Fix: populate **R1365 = 1 kΩ 0402**.
- Temporary equivalent used here: **two 2 kΩ 0402 resistors in parallel = 1.0 kΩ**.
- Related PHY bias resistors for later: **R1368** (`IFPEF_RSET`) for J3 DP, **R1367** (`IFPAB_RSET`) for another PHY.

### J6 BOM populated

- **J6** HDMI connector (replaced with a known-good connector).
- **TMDS:** `C2080–C2087` 0.1 µF; `R1591–R1598` 510 Ω; `LB805–LB812` BLM15AG601SN1D; `R1621–R1628` temporary 0 Ω solder bridges (replace with **5.6 Ω** for long-term/high-speed use).
- **Q851** 2N7002 SOT-23: gate=`NV3V3`, source=`GND`, drain=`HDMI_PD_1` (pulls the 499/510 Ω pulldown rail to GND). **Q851 is N-MOS, not P-MOS.**
- **HPD:** `Q860` 2N7002, `R1644` 10 kΩ to `1V8_AON`, `R1647/R1648` 100 kΩ, `R1634` 0 Ω, `C2114/C2122` 180 pF (reference 220 pF).
- **DDC:** `Q839/Q840` 2N7002DW; `D816/D817` BESD0P2RF-02LRH (bidirectional ESD, orientation irrelevant); `R1582/R1583` 2 kΩ to DDC_5V; `R1589/R1590` 100 kΩ; `C2046/C2055` 0.1 µF; `C2054/C2056` 10 nF; `R1566` 10 kΩ + `R4030` 100 kΩ; `R1543/R1526` 10 kΩ; `C2121` 100 pF.
- **Do NOT populate:** `Q841`, `R1520`, `R1546` — these sit on the GPU AUX/strap pins through the `DP_AUX_PROT` path. With `Q841` + `R1543/R1526` populated, the GPU AUX pins are pulled toward 3.3 V during boot and the **VBIOS does not run** (`GFW=0xBADF5108`, Windows Code 43). Removing `Q841`, `R1520`, `R1546` fixed boot; Q841 is AUX protection for the IFPC DP path, not required for HDMI TMDS.
- Also DNP: `Q845`, `Q852`, `R1575`, `R1605`, `R1559`, `R1524`, `R1536`, `R1533`, `R1525`, `R1390`, `R4019`, `R1618`, `U819`, `U820`.
- Keep `R1644` and `Q860` for HPD.

---

## Software chain

### 1. UEFI: HS51 (`uefi/hs51/`)

Based on the 40HX/CMP unlocker work, extended with 7 gates and TU102 display bring-up:

- 7-gate payload opens:
  - `DEBUGCTRL_PLM 0x0210E0`
  - `FLOORSWEEP_PLM 0x0210DC`
  - `XVE_B_PLM 0x088AB4`
  - `XP3G_PLM0 0x08E1B0`
  - `PMGR_E5C4_PLM 0x00E5C4`
  - `PMGR_E2B0_PLM 0x00E2B0`
  - `PMGR_E2B4_PLM 0x00E2B4`
- PMGR values (TU102 FE/EVGA): `0xE5C8=1`, `0xE2E0=E2E4=0xFFFF0000`, `0x118FB8=0`, `0x118FBC=0`.
- Clears display/Gen3 shadows, sets `EN_SW_OVERRIDE=1`, restores security shadows, closes `DEBUGCTRL`.
- DispPLL init (`0x137270=0x8710000E`, `0x137180`, `E9C0..CC`, `E900..0C`, `EBC4`, `E940..4C`, `E9A0`, `EAC4`, `EAC0`, `EB80..98`, `E8C0=0x10`) with TU102 FE/EVGA values and CMP fallback; polls `0xE8D0 & 0x10` → lock.
- Mirrors `SW_SYS_CAP` and releases VGA claim `0x6254E8`.
- UPHY: temporarily clears `0x211A4` (`FUSE_OPT_SEC_UPHY_WR_SECURE`), `0x61171C=0x7F`, writes 66-word TU102 FE/EVGA UPHY sequence to `0x611750`, commits bit30, restores `0x211A4`.
- Closes all 7 gates (canonical closed values) and chainloads Windows.

Prebuilt: `uefi/hs51/50HXUNLK_HS51.EFI` (SHA256 `AEA68A0A9111502EB5D7A27568FB66613CE660F33D4FF5DB5B7176C1321537F8`).

### 2. VBIOS override (`vbios/`)

Original CMP VBIOS stays in SPI. The driver is given a software override via registry `vbios` (`REG_BINARY`):

- Payload: `vbios/cmp50hx_vbios_override_v2.bin`, 328 704 bytes (`0x50400`, active bank only: `1.bin[0x28600:0x78A00]`), SHA256 `bfc04dd48d46dc14577b179f57735c64ffd2df361cae1e422391e2a4156cfdab`.
- Patcher: `vbios/patch_vbios_cmp50hx_v2.py` (validates hashes, sums, writes 135 patches / 355 changed bytes into the override bank).
- v2 fixes critical v1 bugs:
  - TMDS table `SOR_PLL4` writes for all 4 PLL bands: data offset was shifted by one byte in v1, clearing PLL enable bit 27; v2 matches FE/EVGA (`0x58000500 / 0x48000500 / 0x38000500 / 0x38000500`).
  - TMDS header max clock `0x5258`: `0x57E4` (225 MHz) → `0xEA60` (600 MHz).
- Tables include `J6 HDMI` (DCB[0] `or=2`, i2c=5, connector 1, HPD GPIO27) and `J3 DP` (DCB[1] `or=4`, i2c=7, connector 2, HPD GPIO18), GPIO functions, BIT `T/U/d`, display scripts, TMDS PLL/SEQ, DP PADCTL/LEVELS, Clock Domain/Programming, P-State 3.5.

### 3. Windows registry (`windows/apply_vbios_override_stageA2_test.ps1`)

Target key: `HKLM\SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}\0003` (active CMP instance, `SUBSYS_155410DE`).

- `vbios` = v2 override binary
- `AdapterType=1`, `EnableMsHybrid=0`, `EnableGpuFirmware=1` (keep GSP mode)
- `RMDisableOptimalPowerForPadlinkPll=1`
- `RMDisableDispClkDisablement=1`
- `RmDispLowPowerFeatures=0`
- `RmDispInitLatencyDispclkOptimization=0`
- `RMI2cValidatedPortMask=0x3FF`
- `RMI2cRevalidateDdcPortWAR=1`
- `RMEnableIMP=0`
- `RMDisableDispNotifyCfgCmd=1`
- `RmDisableDisplayMux=17`
- `RmDpuHdcpOffload=0`
- `RmDisableHdcp22=1`
- `RMHdcpOffload=0`

Do **not** set `RmDisableGsp=1` (BSOD 0x3B) or `RmDisableGspLoad=1` with GSP mode.

`windows/rollback_vbios_override_test.ps1` removes the test keys and restores baseline.

### 4. Post-boot Step-5B replay + UPHY HDMI switch

Full GSP-RM (driver 621.47, GSP 620.85.01) resets the display power state during Windows driver init: EFI locks `E8C0=0x10 / E8D0=0x10`, but after Windows `E8C0=0x00 / E8D0=0x01`, so no TMDS despite configured SOR1/HEAD0.

After each Windows boot, run (elevated):

```powershell
python C:\TEST\win_step5b_replay.py --execute
```

This repeats the Step-5B sequence from Windows via ThrottleStop/WinRing0 MMIO:
- PMGR safe registers,
- DispPLL init + poll `0xE8D0 & 0x10` → `lock=1`,
- mirrors + VGA claim release,
- temporarily clears `0x211A4`, writes 66 UPHY words, commits, restores fuse.

Then switch the UPHY pad from DP to HDMI:

```powershell
python C:\TEST\win_uphy_hdmi_switch.py
```

(`0x611754`: `0xA0000000 → 0xA2000001`, PADLINK_F switch mode HDMI.)

Resulting state:

- `0xE8C0 = 0x10`, `0xE8D0 = 0x11` (lock bit4=1)
- `0x612408 = 0x00000F02` (IFPC link A → SOR1)
- SOR1: `PWR=1`, `TEST=0x00800600` (HEAD0 awake), `PLL0=0x05050000`, `PLL2=0x00020000`, `PLL4=0xB8000500`, `PADCTL130=0x00402600`, `PADCTL1B0=0x00C02600`
- HEAD0: `0x6165C0=0x41020038` (HDMI enable bit30=1), AVI/VSI/ACR/GCP active, raster counters running
- R1365 = 1 kΩ (`IFPC_RSET`)

The replay is volatile (full reboot resets it). For permanent operation, either run it from a startup task after driver load or continue research into a persistent host-RM/driver patch (see `docs/`).

---

## Reproducing from scratch (summary)

1. Populate J6 per `hardware/J6_BOM.md`; remove/DNP `Q841`, `R1520`, `R1546`; keep `R1644`; solder **R1365 = 1 kΩ**.
2. Deploy `uefi/hs51/50HXUNLK_HS51.EFI` as `\EFI\50HX\50HXUNLK.EFI` on the ESP (backup original), boot it.
3. Install the `vbios` override + JSON keys from `windows/apply_vbios_override_stageA2_test.ps1 -Execute` (cold boot).
4. Run `python C:\TEST\win_step5b_replay.py --execute` and `python C:\TEST\win_uphy_hdmi_switch.py`.
5. Connect KG277R to J6 HDMI; select 2560×1440 @ 144 Hz.

---

## Evidence and logs

- `logs/fresh_hs_log.txt` — HS51 log: 7 gates open/closed, PMGR `E5C8=1`, DispPLL lock in EFI, PDISP alive.
- `logs/win_step5b_replay_log.txt` — Windows replay: `DISPLL lock=1`, UPHY 66 words, `STEP5B_REPLAY_DONE`.
- `logs/win_pdisp_v2_read_fixed_log.txt` — register dump.
- `logs/win_hdmi_extra_probe_log.txt` — route `0x612408=0xF02`, SOR1/HEAD0/HDMI control/AVI/VSI/GCP.
- `logs/FINAL_PROOF_20261228.md` — final working state: 2560×1440@143 on NVIDIA, KG277R active on NVIDIA UID4352, PCIe x16.
- `docs/DISPLAY_DEEP_RESEARCH_20261228.md` — 22-section research log (driver RE, VBIOS tables, board, UPHY, CM40HX/Cyridd references).
- `docs/MINI_REPORT_TMDS.md` — TMDS debugging summary and R1365 discovery.

---

## What did NOT work / known pitfalls

- **Hardware VBIOS flash (tables-only hybrid)** via CH341A: flash verified (SHA `fc378254…`), but boot failed with `GFW=0xBADF5108` — later root-caused to the populated `Q841`/AUX strap path, not necessarily the VBIOS itself. Not needed for this working path; SPI remains stock.
- **Host-RM driver mode** (`EnableGpuFirmware=0`, `RmDisableGspLoad=1`) with 621.47 needs a KernelDisplay patch; our first patch (`0F95C0→B00190` etc.) caused a NULL-pointer boot loop (`0x1E`); a corrected V2 exists (`windows/patch_nvlddmkm_hostrm.py` + signed test binary not included) but was not needed once replay worked.
- **`EnableGpuFirmware=0x12`** gave Code 43 on 621.47.
- **Q841 populated** causes boot failure (`GFW=0xBADF5108`, Code 43) because GPU AUX/strap pins are pulled through `Q841 → R1543/R1526` to 3.3 V.
- **Q851 expectation:** N-MOS pulls `HDMI_PD_1` to **GND**, not 3.3 V.

---

## Credits / prior work

This work builds on:

- [cat3399/cmp40hx-display-unlock](https://github.com/cat3399/cmp40hx-display-unlock) — CMP 40HX display unlock proof, 7-gate UEFI patch, registry override + RM keys.
- [Cyridd/cmpunlocker](https://github.com/Cyridd/cmpunlocker) — 7-gate PDISP payload format, host-RM/GSP profiles, issues #44/#50/#55.
- [Panchovix/nvidia-windows-vbios-vix-loader](https://github.com/Panchovix/nvidia-windows-vbios-vix-loader) — `vbios` override loader/verification.
- NVIDIA open-gpu-kernel-modules / nouveau register knowledge for TU102/SOR/HEAD/UPHY.

CMP 50HX (TU102) adaptation, J6 hardware bring-up, R1365 bias fix, VBIOS v2 override and Windows Step-5B replay: **He & worm shadow**, 2026-12-28.

---

## Donate / Благотворительность

If this work helped you, donations are welcome. Full details in [`DONATE.md`](DONATE.md):

- **USDT TON:** `UQBj5ND0wIPFfTkq-xuo09KuSTye3PURbiiut5s-GTdr0-GE`
- **TRON (TRC20):** `TS92vPemewJacx63x9ruk8mG3wj67TVaC5`
- **Ethereum (ERC20):** `0xeE6aC38c70Af31A88F25C2b1f215C036275D672d`
- **BNB Smart Chain (BEP20):** `0xeE6aC38c70Af31A88F25C2b1f215C036275D672d`
- **Solana (SOL):** `5RTnqtF2MSn5LCsooP2R6Gi4pPgKWw6MbdpyL3PQF12u`
- **Сбербанк СБП / Озон СБП (другие банки сейчас не активны):** `79632177850`

---

## License

MIT (see `LICENSE`). UEFI source retains its upstream license (`uefi/hs51/LICENSE-40HX-UNLOCK`). NVIDIA VBIOS-derived data is provided for research/interoperability on personally owned hardware; no NVIDIA binary driver is included.
