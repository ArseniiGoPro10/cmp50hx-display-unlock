# HS58 — 68 SM (GPC4 FLR) + persistent PCIe Gen3 capability on CMP 50HX

> [!IMPORTANT]
> **PCIe Gen3 x16 works — but it needs the SS0/SS1 FEAT SM-speed/Tensor unlock too (verified 2027-01-01).**
> Root cause of the earlier Gen3 "slowdown" was found: with `50HX Gen2 Auto` disabled for Gen3, nobody ran the volatile `SS0/SS1` FEAT override (`0x409664=0x88888888`, `0x40966C=0x00000008`, `0x409650=0xFFFFFFFF`). Without it the GPU stayed at `SS0=0x00024004` / `SS1=0x00000007` (reduced SM/Tensor speed), so Bright Memory RT (2560×1440, RTX High, DLSS Performance) fell from **66.43 FPS (Gen3 + SS0/SS1)** to **20.69 FPS (Gen3 without SS unlock)** while 68 SM, RT throughput, clocks and Gen3 x16 link training all looked normal. With `win_ss_unlock.py` called by `gen3_auto_start.ps1` before `win_gen3_auto.py`, Gen3 x16 + 68 SM gives **mean 66.43 FPS at 2560×1440 DLSS Performance** (same as the old Gen2 66.80 FPS run), **45.66 FPS at 2560×1440 DLSS Quality**, **100.80 FPS at 1920×1080 DLSS Performance** and **71.94 FPS at 1920×1080 DLSS Quality**. Keep `50HX Gen3 Auto` + SS unlock Ready; `50HX Gen2 Auto` stays Disabled.


HS58 is the **HS57 68 SM** stack (J6 HDMI 144 Hz + J3 DisplayPort 1.4 200/245 Hz, RT cores, NVDEC/NVENC/NVJPG codecs, dynamic HDMI-audio BAR relay, GPC4 two-pass PCIe FLR) plus the **Gen3 capability fix** that lets Windows keep `LnkCap = 00453d03` (PCIe Gen3 x16) after the GPU/DRV initialization instead of clamping the card back to Gen2.

> [!TIP]
> **New project goal (2027-01-02): 70 SM by per-SM masking in defective TPCs.** Each defective TPC was found to contain **one bad SM + one healthy SM**; the next target is to disable **one SM in each defective TPC** and keep the healthy partner SM (68 → 70 SM). HS58 remains the current clean **68 SM** build; no working per-SM disable/floor-sweep mask is known yet (TU102 fuse docs list per-TPC bits; tested CWD/FE TPC controls drop both SMs).

**Verified on the test unit (2026-12-31, cold boot with `BIOS = Gen3` and Intel iGPU connected at boot):**
- **68 SM / 4352 CUDA cores / 68 RT cores**, device Code 0, J3 DP 2560×1440 @ 200 Hz restored automatically after Gen3 training.
- Windows sees **GPU `CAP=00453d03`, `CAP2=0e`, `CTL2=0003`; root `CAP=0261ad03`, `CTL2=0043`**; `8841C=20b48d00`, `8C1C0=00130036`, `8C2C0=060731b2`, `8872C=0`, `21250/2157C/21580=0`.
- After the Windows task `50HX Gen3 Auto` (see `../../windows/`) issues RM `NV2080_CTRL_CMD_BUS_SET_PCIE_SPEED (0x20801805)` speed **2 then 3**, the PCIe link trains to **Gen3 x16**; direct PCIe config under load: **GPU `CAP=00454d03` (Gen3 max), `CTL2=0003`, `STA=1103`, `STA2=001f`; ROOT `CAP=0261ad03`, `CTL2=0043`, `STA=d103`, `STA2=001e`**; GPU-Z shows `PCIe x16 3.0 @ x16 3.0`.

## What changed vs HS57

In HS57, Pass 2 after the PCIe FLR arrives with `EN_SW_OVERRIDE = 1`, and the normal Row-0 re-sense/restore path could leave Windows clamping `LnkCap` to Gen2 (`00453d02`, `CAP2=6`) even though the EFI wrote the Gen3 shadows/policy. HS58 adds the HS46-style `EN=0` re-sense while preserving the GPC4/floorsweep state:

1. **Snapshot all 960 fuse shadows before `EN=0`** (Pass 2, after FLR, while `EN_SW_OVERRIDE=1` and GPC4/PES/TPC/RT/codec shadows are already active).
2. Force `EN_SW_OVERRIDE (0x21040) = 0`, run the Row-0 re-sense so the silicon `DISABLE_SW_OVERRIDE` latch is cleared, verify `EN=0`, then restore `EN=1`.
3. Restore **all** snapshotted shadows (so the GPC4-cleared shadows survive, not factory defaults) and explicitly attempt the two Row-0 keys `0x21324 = 4`, `0x215A8 = 1` (`[HS58] ROW0_KEYS` — on our card readback stays `0/0`, writes don't stick, but the build still preserves 68 SM + Gen3 capability; they are kept for HS46 parity).
4. Apply the Gen3 policy (no EFI `LnkCtl2.TLS=3` write — Windows sets TLS 3 itself after seeing the capability).
5. Close gates, display/audio step, chainload Windows. Log path: `\hs58_log.txt`.

Verified boot log (`../../logs/hs58_boot_log.txt`): `[HS58] EN forced 0 -> 00000000`, `[HS58] ROW0_KEYS 21324=00000000 215a8=00000000`, `RESTORE attempted=20`, `[HS57] PASS2 continue: EN=00000001 TOPO gr=0a050006 ring=00000006 ptopfs=0000001d st=00000000/00000000/00000004`, `CHAINLOAD Windows Boot Manager now`.

## Why a Windows task is still needed (P8 → RM → 200 Hz)

HS58 only makes Windows **keep Gen3 capability**. The actual link change is done from Windows by `windows\win_gen3_auto.py` → RM `SET_PCIE_SPEED(2)` then `(3)`. On CMP 50HX:
- RM `SET_PCIE_SPEED(2)` is accepted only when the GPU is in **P8** (otherwise `0x56 NV_ERR_NOT_SUPPORTED`).
- CMP 50HX does not self-drop P-state (see `../../../cmp50hx_research/cmp50hx-unlock/idle-governor/README.md`); with the **Intel iGPU connected at boot** (boot-time enumeration; hot-plug later does not reproduce it) the GPU is in `P8` at task time. Without iGPU at boot it stays `P0` and RM refuses (`0x56`).
- After `SET(2)` returns `0`, wait ~6 s for Gen2 training, then `SET(3)` (often `0x56` on the first attempt, `0x0` on retry).
- The wrapper then restores **2560×1440 @ 200 Hz** (`windows\set_refresh.ps1 -Hz 200`) and wakes the monitor; after that the GPU may return to P0 while the trained Gen3 link stays.

Do **not** force P8 via NVAPI while the display is active — that crashed `nvlddmkm` (`BSOD 0x7e`) on the test unit. See `../../logs/PCIE_GEN3_UNLOCK_20261231.md`.

## Files

- `50HXUNLK_HS58_68SM_GEN3.EFI` — HS58 build: 68 SM (GPC4 TPC0,1,3,4,5 + GPC2 TPC01) + persistent Gen3 capability package. **628,818 B, SHA256 `200E2BA3ABDE5611E436CBB5A2AEEEEE0D1366A830E3AD43F2A9CFA4D60EA8A7`**.
- `unlock50x_v1.c`, `build.sh` (gnu-efi; output `50HXUNLK_HS58_68SM_GEN3.EFI`), `blobs/` — source/payloads.
- `install-linux.sh`, `sign-efi.sh` — ESP installer / Secure Boot signer (default `50HXUNLK_HS58_68SM_GEN3.EFI`).
- `LICENSE-40HX-UNLOCK` — upstream payload license.
- Windows side: `../../windows/win_gen3_auto.py`, `nv_rm_gen3.py`, `gen3_auto_start.ps1`, `set_refresh.ps1`, `register_gen3_task.ps1`, task `50HX Gen3 Auto`.
- Full write-up + logs: `../../logs/PCIE_GEN3_UNLOCK_20261231.md`.

## Quick install (test-unit layout)

1. Keep **BIOS PCIe slot speed = Gen3**; keep the **Intel iGPU display connection present at boot** alongside CMP DP.
2. Back up `\EFI\50HX\50HXUNLK.EFI`; copy `50HXUNLK_HS58_68SM_GEN3.EFI` there as `50HXUNLK.EFI`. (Linux: `sudo bash install-linux.sh`.)
3. Copy `windows\win_gen3_auto.py`, `nv_rm_gen3.py`, `gen3_auto_start.ps1`, `set_refresh.ps1`, `register_gen3_task.ps1` to `C:\TEST`. Keep `50HX Display Auto`; **disable `50HX Gen2 Auto`** (the Gen2 policy/task must not overwrite Gen3).
4. Run elevated `powershell -ExecutionPolicy Bypass -File C:\TEST\register_gen3_task.ps1` (LogonTrigger +35 s, Interactive/Highest).
5. Cold boot (power off/on). After login, `50HX Gen3 Auto` waits for `50HX Display Auto`, blanks the monitor briefly, sees `P8, Disabled`, runs `SET_PCIE_SPEED(2)` → waits 6 s → `SET_PCIE_SPEED(3)` (retries), verifies `cur=Gen3 x16`, wakes the monitor and sets 200 Hz.

## Warnings

> **Experimental / use at your own risk.** Enabling fused-off GPC4/TCP silicon depends on the individual card; TPC2 is defective on the test unit and excluded from all builds. Keep a backup of the working EFI. All EFI writes are volatile — no fuse/OTP/SPI writes; a cold power cycle restores factory state. The Windows Gen3 path is volatile too (EFI + task each boot). Do not force NVAPI P-state with an active display. CMP 50HX power delivery is partially unpopulated — watch power/thermals at sustained 225 W.

Previous generation: `../hs57/README.md` (HS57 68 SM without the Gen3 fix), `../hs56/` (stable 56 SM slim + RT + codecs + DP/HDMI), `../../logs/GPC4_FLR_UNLOCK_20261231.md`.
