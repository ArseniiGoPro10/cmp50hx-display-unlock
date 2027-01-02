# Windows scripts

> [!IMPORTANT]
> **PCIe Gen3 x16 works — but it needs the SS0/SS1 FEAT SM-speed/Tensor unlock too (verified 2027-01-01).**
> Root cause of the earlier Gen3 "slowdown" was found: with `50HX Gen2 Auto` disabled for Gen3, nobody ran the volatile `SS0/SS1` FEAT override (`0x409664=0x88888888`, `0x40966C=0x00000008`, `0x409650=0xFFFFFFFF`). Without it the GPU stayed at `SS0=0x00024004` / `SS1=0x00000007` (reduced SM/Tensor speed), so Bright Memory RT (2560×1440, RTX High, DLSS Performance) fell from **66.43 FPS (Gen3 + SS0/SS1)** to **20.69 FPS (Gen3 without SS unlock)** while 68 SM, RT throughput, clocks and Gen3 x16 link training all looked normal. With `win_ss_unlock.py` called by `gen3_auto_start.ps1` before `win_gen3_auto.py`, Gen3 x16 + 68 SM gives **mean 66.43 FPS at 2560×1440 DLSS Performance** (same as the old Gen2 66.80 FPS run), **45.66 FPS at 2560×1440 DLSS Quality**, **100.80 FPS at 1920×1080 DLSS Performance** and **71.94 FPS at 1920×1080 DLSS Quality**. Keep `50HX Gen3 Auto` + SS unlock Ready; `50HX Gen2 Auto` stays Disabled.

> [!TIP]
> **New goal (2027-01-02): 70 SM** — defective TPCs each have 1 bad SM + 1 healthy SM; disable one SM in each defective TPC and keep the healthy partner SM. Current clean state remains 68 SM (HS58).


- `apply_vbios_override_stageA2_test.ps1` - apply VBIOS v2 override + Stage A2 RM keys (dry-run by default; `-Execute` to apply). VBIOS override v2 includes both J6 HDMI and J3 DP tables.
- `rollback_vbios_override_test.ps1` - remove override/test keys, restore baseline.
- `apply_stageC_gsp_modes_test.ps1` - experimental GSP mode switch; not needed for the working route (Default/HostRM gave Code 43 on 621.47).
- `win_step5b_replay.py` - volatile post-boot replay of PMGR/DispPLL/UPHY (`--execute`); required after each Windows boot with GSP mode (for both HDMI and DP).
- `win_uphy_dp_switch.py` - switch UPHY pad PADLINK_F to DisplayPort for J3 (`0x611754 = (old & 0xFCFFFFFE) | 0x02000000` -> `0xA2000000`).
- `win_uphy_hdmi_switch.py` - switch UPHY pad PADLINK_F to HDMI for J6 (`0x611754 = 0xA2000001`).
- `display_profile.txt` - output profile used by `display_auto_start.ps1`: `DP` (default, J3), `HDMI` (J6 fallback), or `DP_ONCE` (one-shot DP test, then automatically reverts to `HDMI`). Both connectors share the single UPHY switch, so only one is active at a time.
- `win_ss_unlock.py` - volatile FEAT `SS0/SS1` SM-speed/Tensor unlock via inpoutx64 BAR0 MMIO (`PLM=0xFFFFFFFF`, `SS0=0x88888888`, `SS1=0x00000008`, `READOUT1=0`); called by `gen3_auto_start.ps1` before `win_gen3_auto.py` (required in Gen3 mode because `50HX Gen2 Auto` is disabled).
- `win_gen2_kick.py` (uses `win_retrain.py`) - Windows-stage PCIe Gen2 policy + single link retrain, plus volatile SS0/SS1 compute unlock (FP32 ~13.3 TFLOPS, FP16 Tensor dense ~106.8 TFLOPS). Run elevated after driver load. **Keep `50HX Gen2 Auto` disabled when using HS58 Gen3** - the Gen2 policy would overwrite the Gen3 state.
- `gen2_auto_start.ps1`, `register_gen2_task.ps1` - scheduled task `50HX Gen2 Auto` (AtStartup, 20 s delay, SYSTEM) that waits for `nvlddmkm`/`nvidia-smi` and runs `win_gen2_kick.py` on every Windows start. Disabled on the Gen3 test unit.
- `display_auto_start.ps1`, `register_display_task.ps1` - scheduled task `50HX Display Auto` (AtStartup, 30 s delay, SYSTEM) that waits for the driver, runs `win_step5b_replay.py --execute` (up to 2 attempts), then applies the selected display profile (`win_uphy_dp_switch.py` or `win_uphy_hdmi_switch.py`) on every Windows start.
- `nv_rm_gen3.py` - NVIDIA RM helper via `\\.\NvAdminDevice` (ported from Cyridd/cmpunlocker): queries `BUS_GET_INFO_V2` (`GEN_INFO`) and issues `NV2080_CTRL_CMD_BUS_SET_PCIE_SPEED (0x20801805)` with `query` / `set` / `set3` modes (`set [max_attempts]`). Must run elevated.
- `win_gen3_auto.py` - **HS58 persistent Gen3 helper**: checks RM `GEN_INFO`; if already Gen3 exits 0; if already Gen2 skips `SET_PCIE_SPEED(2)`; otherwise blanks the monitor via DPMS and waits for `P8 + display_active=Disabled`, issues `SET_PCIE_SPEED(2)`, waits 6 s, then `SET_PCIE_SPEED(3)` up to 12 retries (1 s apart), verifies `cur=Gen3 x16`, always wakes the monitor. Logs `C:\TEST\win_gen3_auto_log.txt`. Requires the Intel iGPU connected at boot (GPU must be in P8 at task time; otherwise RM returns 0x56).
- `gen3_auto_start.ps1` - scheduled-task wrapper for `50HX Gen3 Auto`: waits for `nvlddmkm`/`nvidia-smi`, waits for `50HX Display Auto` to finish (`display_auto_start_log.txt` has `=== display_auto_start done ===` after current boot; overlap would keep GPU at P0), runs `win_gen3_auto.py`, and on success restores **2560×1440 @ 200 Hz** with `set_refresh.ps1 -Hz 200`. Logs `C:\TEST\gen3_auto_task_log.txt`.
- `set_refresh.ps1` - sets primary display refresh rate via `ChangeDisplaySettingsEx` (e.g. `-Hz 200`); used by `gen3_auto_start.ps1` after Gen3 training.
- `register_gen3_task.ps1` - registers scheduled task `50HX Gen3 Auto` for the current user: LogonTrigger +35 s delay, Interactive + Highest, action `powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "C:\TEST\gen3_auto_start.ps1"`, 5 min limit; also disables `50HX Gen2 Auto` if enabled. Run elevated.
- `win_pdisp_v2_read_fixed.py`, `win_hdmi_extra_probe.py` - read-only diagnostics.
- `registry_gpu_0003_snapshot_20261228_pre_override_baseline.json` - **baseline snapshot taken BEFORE applying the override** (no `vbios`, no Stage A2 keys, `EnableMsHybrid=1`); not the final working configuration.
- `patch_nvlddmkm_hostrm.py` - experimental host-RM KernelDisplay patch (not used in the final working route; V1 caused boot loop; V2 adds P0).

**Important Gen3 notes:** put `win_gen3_auto.py`, `nv_rm_gen3.py`, `gen3_auto_start.ps1`, `set_refresh.ps1` and `register_gen3_task.ps1` into `C:\TEST`. Do **not** force GPU P8 via NVAPI (`NvAPI_GPU_SetForcePstate`) while the display is active - our test caused an `nvlddmkm` BSOD `0x7e`. See `..\logs\PCIE_GEN3_UNLOCK_20261231.md`.
