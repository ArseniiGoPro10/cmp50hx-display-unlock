# J6 HDMI (IFPC link A) BOM and board notes

Reference boardview: PG150 / `PG150C03.cad`. J6 is on the top side; all passives and transistors below are on the bottom side.

## Critical PHY bias resistor

| Ref | Value | Net / location | Status on CMP |
|---|---|---|---|
| **R1365** | **1.00 kΩ 0402** | `IFPC_RSET` (G1.BK27) ↔ GND, bottom `(2035.039, 2258.268)` | **DNP on CMP — MUST be populated** |
| R1368 | 1.00 kΩ 0402 | `IFPEF_RSET` ↔ GND, bottom `(1995.669, 2282.284)` | Needed later for J3 DP (IFPE) |
| R1367 | 1.00 kΩ 0402 | `IFPAB_RSET` ↔ GND, bottom `(1997.756, 2100.079)` | Not needed for J6/J3 |

Without R1365 the IFPC TMDS/DP PHY has no bias current and produces no TMDS output even with SOR1/HEAD0/HDMI registers fully active.

Temporary fix used: two 2 kΩ 0402 in parallel = 1.0 kΩ.

## TMDS chain

`GPU ball` → `C2080–C2087 (0.1 µF)` → node `_C1` (`R1591–R1598` 510 Ω to beads + `R1621–R1628` series) → `J6 pin`

| J6 pin | Signal | C | R pull-down | LB | R series |
|---|---|---|---|---|---|
| 12 | TXC− | C2080 | R1591 | LB805 | R1621 |
| 10 | TXC+ | C2081 | R1592 | LB806 | R1622 |
| 9 | TXD0− | C2082 | R1593 | LB807 | R1623 |
| 7 | TXD0+ | C2083 | R1594 | LB808 | R1624 |
| 6 | TXD1− | C2084 | R1595 | LB809 | R1625 |
| 4 | TXD1+ | C2085 | R1596 | LB810 | R1626 |
| 3 | TXD2− | C2086 | R1597 | LB811 | R1627 |
| 1 | TXD2+ | C2087 | R1598 | LB812 | R1628 |

- `C2080–C2087`: 0.1 µF X7R 0402.
- `R1591–R1598`: 510 Ω 0402.
- `LB805–LB812`: BLM15AG601SN1D (ferrite beads, DCR < 1 Ω — not 600 Ω resistors).
- `R1621–R1628`: temporary 0 Ω solder bridges; **5.6 Ω** recommended for long-term / high TMDS rates (reference 6.04 Ω).
- `Q851`: 2N7002 SOT-23, pin1 gate=`NV3V3`, pin2 source=`GND`, pin3 drain=`HDMI_PD_1` (pulls the 499/510 Ω pulldown node to GND).
- `C2070–C2077` belong to the alternative DP J2 path, not J6.

## DDC / HPD / AUX

- DDC: `J6.15/16` → `Q839/Q840` (2N7002DW) → `R1582/R1583` 2 kΩ to `DDC_5V`; `D816/D817` bidirectional ESD (BESD0P2RF-02LRH, orientation irrelevant); `R1589/R1590` 100 kΩ; `C2046/C2055` 0.1 µF; `C2054/C2056` 10 nF; `R1566` 10 kΩ + `R4030` 100 kΩ; `R1543/R1526` 10 kΩ; `C2121` 100 pF; `U825` DDC_5V switch.
- HPD: `J6.19` → `R1634` 0 Ω 0603 → `R1647/R1648` 100 kΩ + `Q860` 2N7002 → `R1644` 10 kΩ to `1V8_AON`; `C2114/C2122` 180 pF to GND.
- **Do not populate Q841, R1520, R1546** for the working configuration. `Q841` (plus `R1631` gate pull-up to 12 V and `R1543/R1526` to 3.3 V) pulls GPU AUX/strap pins high during power-on, preventing VBIOS POST (`GFW=0xBADF5108`, Windows Code 43). Q841 is AUX protection for the IFPC DP path, not needed for HDMI TMDS.
- Keep DNP: `Q845`, `Q852`, `R1575`, `R1605`, `R1559`, `R1524`, `R1536`, `R1533`, `R1525`, `R1390`, `R4019`, `R1618`, `U819`, `U820`.

## J3 DP (future, not populated in this milestone)

J3 is DP-E on IFPE link A; HPD = GPIO18 (`HOTPLUG_E`), AUX = AUX4 / CCB[7]. Needs J3 connector + full DP BOM and **R1368 (IFPEF_RSET)** for PHY bias. Goal: 2K 245 Hz via DP 1.4.
