# BME280 condensed datasheet references

Condensed extracts of the Bosch Sensortec BME280 datasheet
(`~/tmp/bst-bme280-ds002.pdf`, doc number **BST-BME280-DS001-23**,
Revision 1.23, 01/2022; 60 pages, PDF page numbers == printed page numbers).

These markdown files exist so future coding agents can consult sensor facts
(register maps, compensation formulas, bus protocols, timing) without
re-reading the PDF. Faithful condensations: prose dropped, tables/formulas
kept. Datasheet quirks/typos are flagged inline rather than silently fixed.

| File | Datasheet chapters | Pages |
|---|---|---|
| `01_specifications.md` | 1 (general/humidity/pressure/temperature spec), 2 (absolute max ratings) | 8–13 |
| `02_functional_description.md` | 3 (power management, sensor modes, measurement flow, IIR filter, recommended modes, noise) | 14–22 |
| `03_compensation_and_trimming.md` | 4 (data readout, trimming parameters, integer compensation) + 8/Appendix A (double-precision + 32-bit fixed-point formulas) | 23–26, 49–50 |
| `04_register_map.md` | 5 (memory map, BMP280 compatibility, all registers 0xD0–0xFE with bit tables) | 26–31 |
| `05_digital_interfaces.md` | 6 (interface selection, I²C, SPI 3-/4-wire, interface timing parameters) | 32–37 |
| `06_pinout_timing_selftest.md` | 7 (pinout, connection diagrams, package — condensed), 9/Appendix B (measurement time & current), 10 (self test) | 38–57 |

Not extracted: Ch 11 (legal disclaimer), Ch 12 (document history) — boilerplate.