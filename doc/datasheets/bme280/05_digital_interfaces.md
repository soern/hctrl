# BME280 Digital Interfaces (I²C and SPI)

Source: Bosch Sensortec, BME280 Data sheet, Document number BST-BME280-DS001-23,
Revision_1.23_012022 — Chapter 6 "Digital interfaces" (pp. 32–37), Tables 32–34,
Figures 8–15.

The BME280 acts as a **slave** for both protocols.

- **I²C**: compatible with Philips I²C Specification v2.1; supports Standard, Fast and High
  Speed modes.
- **SPI**: supports SPI mode '00' (CPOL=CPHA='0') and mode '11' (CPOL=CPHA='1'), in both
  4-wire and 3-wire configurations.

Supported transactions: single byte write, multiple byte write (pairs of register
address + data), single byte read, multiple byte read (single register address,
auto-incremented).

## 6.1 Interface selection

Selection is automatic, based on the CSB pin level at power-on-reset:

| CSB connection | Active interface | Notes |
|---|---|---|
| CSB tied to VDDIO | I²C | |
| CSB pulled low (GND) | SPI | |

- Once CSB has been pulled down even briefly (regardless of whether any clock occurred),
  I²C is **disabled until the next power-on-reset**. This prevents SPI traffic from being
  mis-decoded as I²C data.
- Device startup is deferred until both VDD and VDDIO are established, so power-up order
  cannot cause wrong protocol detection.
- If I²C is used and CSB is driven by a programmable pin (not hardwired to VDDIO), that pin
  must already output the VDDIO level during the device's power-on-reset; otherwise the
  device stays locked in SPI mode and ignores I²C commands.

## 6.2 I²C interface

### Pins and electrical notes

- SCK → SCL (serial clock), SDI → SDA (data), SDO → slave-address LSB.
- SDA and SCL are **not pure open-drain**; both pads contain ESD protection diodes to VDDIO
  and GND.
- The device performs **no clock stretching**; SCL is a high-Z input without drain capability.
- SDI is bidirectional with open-drain to GND: it **must be externally pulled up to VDDIO**.
- **SDO must never be left floating** — the address LSB would be undefined.

### Device address

7-bit address = `111011X`, where X = SDO level:

| SDO | 7-bit address | Byte (shifted) |
|---|---|---|
| GND | 1110110 | 0x76 |
| VDDIO | 1110111 | 0x77 (same as BMP280) |

### Protocol abbreviations

- `S` = Start, `P` = Stop
- `ACKS` = acknowledge by slave, `ACKM` = acknowledge by master, `NACKM` = not-acknowledge by master

### 6.2.1 I²C write (multi-byte, not auto-incremented)

1. Start condition `S`.
2. Send slave address in **write mode** (RW=0): `111011X0`. Slave ACKs (`ACKS`).
3. Send register address byte (e.g. A0h). Slave ACKs.
4. Send register data byte. Slave ACKs.
5. Repeat step 3–4 with explicit register address for each subsequent byte.
6. Stop condition `P`.

### 6.2.2 I²C read (multi-byte, auto-incremented)

1. Start `S`, slave address in **write mode** `111011X0`, ACKS.
2. Send the target register address (e.g. F6h), ACKS.
3. **Repeated start** `S` (or a stop then start), then slave address in **read mode**
   `111011X1`, ACKS.
4. Slave sends data byte from the (auto-incremented) register; master ACKs each byte to
   continue.
5. Master sends **NACKM** followed by **stop** `P` to end the read.

Burst reads auto-increment the register address internally, so multiple consecutive
registers can be read in one transaction (datasheet example reads F6h then F7h).

## 6.3 SPI interface

### Pins

- **CSB**: chip select, active low, integrated pull-up resistor to VDDIO.
- **SCK**: serial clock.
- **SDI**: serial data input; data input/output in 3-wire mode.
- **SDO**: serial data output; hi-Z in 3-wire mode.

### Mode and wiring

- Compatible with SPI mode '00' (CPOL=CPHA='0') and mode '11' (CPOL=CPHA='1').
  The mode is **auto-selected by the value of SCK after the CSB falling edge**.
- Two physical modes: **4-wire** and **3-wire**; the protocol is identical for both.
  3-wire mode is selected by writing '1' to the `spi3w_en` register bit (0x70, bit 0).
  In 3-wire mode SDI carries data both in and out; SDO is tri-state (hi-Z).

### Bit behavior

- Data on SDI is **latched on the SCK rising edge**; SDO **changes on the SCK falling edge**.
- Communication starts when CSB goes low and stops when CSB goes high; **SCK must be
  stable during CSB transitions**.
- Bit order is MSB first (bit7 … bit0).
- Only **7 bits** of the register address are used: bit 7 of the address byte is the
  **RW bit** (RW=0 write, RW=1 read). Example: register 0xF7 is addressed as 0x77 on the
  wire for a write; for a read the byte 0xF7 is sent.

### 6.3.1 SPI write

1. Pull CSB low.
2. Send control byte: `{RW=0, addr[6:0]}` (7-bit register address, bit7=0).
3. Send data byte.
4. Repeat steps 2–3 for each register/data pair — **multiple pairs can be written without
   raising CSB** (each pair has its own explicit address; no auto-increment).
5. Raise CSB to end the transaction.

### 6.3.2 SPI read

1. Pull CSB low.
2. Send one control byte: `{RW=1, addr[6:0]}`.
3. Data bytes are then clocked out of SDO (SDI in 3-wire mode), with the register address
   **auto-incremented**; keep clocking for as many bytes as desired.
4. Raise CSB to end the read.

## 6.4 Interface parameter specification

### 6.4.1 General interface parameters (Table 32)

| Parameter | Symbol | Condition | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| Input low level | Vil_si | VDDIO = 1.2 V to 3.6 V | | | 20 | %VDDIO |
| Input high level | Vih_si | VDDIO = 1.2 V to 3.6 V | 80 | | | %VDDIO |
| Output low level I²C | Vol_SDI | VDDIO = 1.62 V, Iol = 3 mA | | | 20 | %VDDIO |
| Output low level I²C | Vol_SDI_1.2 | VDDIO = 1.20 V, Iol = 3 mA | | | 23 | %VDDIO |
| Output low level SPI | Vol_SDO | VDDIO = 1.62 V, Iol = 1 mA | | | 20 | %VDDIO |
| Output low level SPI | Vol_SDO_1.2 | VDDIO = 1.20 V, Iol = 1 mA | | | 23 | %VDDIO |
| Output high level | Voh | VDDIO = 1.62 V, Ioh = 1 mA (SDO, SDI) | 80 | | | %VDDIO |
| Output high level | Voh_1.2 | VDDIO = 1.20 V, Ioh = 1 mA (SDO, SDI) | 60 | | 70 | %VDDIO |
| Pull-up resistor | Rpull | internal CSB pull-up to VDDIO | 120 | 190 | | kΩ |
| I²C bus load capacitor | Cb | on SDI and SCK | | | 400 | pF |

### 6.4.2 I²C timings (Table 33)

Abbreviations: "S&F mode" = standard and fast mode, "HS mode" = high speed mode,
Cb = bus capacitance on SDA.

| Parameter | Symbol | Condition | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| SDI setup time | tSU;DAT | S&F mode | | 160 | | ns |
| SDI setup time | tSU;DAT | HS mode | | 30 | | ns |
| SDI hold time | tHD;DAT | S&F mode, Cb ≤ 100 pF | | | 80 | ns |
| SDI hold time | tHD;DAT | S&F mode, Cb ≤ 400 pF | | | 90 | ns |
| SDI hold time | tHD;DAT | HS mode, Cb ≤ 100 pF | | | 18 | ns |
| SDI hold time | tHD;DAT | HS mode, Cb ≤ 400 pF | | | 24 | ns |
| SCK low pulse | tLOW | HS mode, Cb ≤ 100 pF, VDDIO = 1.62 V | | | 160 | ns |
| SCK low pulse | tLOW | HS mode, Cb ≤ 100 pF, VDDIO = 1.2 V | | | 210 | ns |

Notes on internal added delays (Figure 14 shows tBUF, tr/tf, tHDSTA, tHDDAT, tSUDAT,
tSUSTA, tSUSTO):

- Input delay between SDI and SCK inputs: SDI is delayed vs SCK by typically **100 ns**
  in Standard/Fast modes, typically **20 ns** in High Speed mode.
- Output delay from SCK falling edge to SDI output propagation: typically **140 ns** in
  Standard/Fast modes, typically **70 ns** in High Speed mode.

(The datasheet text gives these as typical values; the min/typ/max columns for the table
rows above that were extracted from the text layer may be incomplete — consult Table 33
in the PDF if edge-exact timing is needed.)

### 6.4.3 SPI timings (Table 34)

All timings apply to both 4-wire and 3-wire SPI. (Figure 15 shows T_hold_csb,
T_setup_csb, T_low_sck, T_high_sck, T_setup_sdi, T_hold_sdi, T_delay_sdo.)

| Parameter | Symbol | Condition | Min | Typ | Max | Unit |
|---|---|---|---|---|---|---|
| SPI clock input frequency | F_spi | | 0 | | 10 | MHz |
| SCK low pulse | T_low_sck | | | | 20 | ns |
| SCK high pulse | T_high_sck | | | | 20 | ns |
| SDI setup time | T_setup_sdi | | | | 20 | ns |
| SDI hold time | T_hold_sdi | | | | 20 | ns |
| SDO output delay | T_delay_sdo | 25 pF load, VDDIO = 1.6 V min | | | 30 | ns |
| SDO output delay | T_delay_sdo | 25 pF load, VDDIO = 1.2 V min | | | 40 | ns |
| CSB setup time | T_setup_csb | | | | 20 | ns |
| CSB hold time | T_hold_csb | | | | 20 | ns |

Driver implication: at 10 MHz SCK each half-period is ≥ 50 ns, so the 20 ns
setup/hold/pulse limits are comfortably met; budget ≥ 30/40 ns for valid SDO data after
the SCK falling edge depending on VDDIO.