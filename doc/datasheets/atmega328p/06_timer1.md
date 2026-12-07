# ATmega328P — 16-bit Timer/Counter1 with PWM

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel DataSheet **7810D–AVR–01/15**, Chapter 15 "16-bit Timer/Counter1 with PWM" (pp. 89–113).

## Features

- True 16-bit design (allows 16-bit PWM)
- Two independent output compare units (A, B)
- Double buffered output compare registers
- One input capture unit with noise canceler
- Clear timer on compare match (auto reload)
- Glitch-free, phase correct PWM
- Variable PWM period
- Frequency generator
- External event counter
- Four independent interrupts: TOV1, OCF1A, OCF1B, ICF1

Module must be enabled: write 0 to `PRTIM1` in PRR (§9.11.3).

## Definitions

| Term | Meaning |
|---|---|
| BOTTOM | Counter = 0x0000 |
| MAX | Counter = 0xFFFF |
| TOP | Highest value in the count sequence; fixed (0x00FF, 0x01FF, 0x03FF) or from OCR1A or ICR1 depending on mode |

## Accessing 16-bit Registers (TCNT1, OCR1A/B, ICR1)

- All three are 16-bit, accessed over the 8-bit bus via one shared 8-bit **TEMP** register holding the high byte.
- **16-bit write: high byte first, then low byte.** Writing the low byte copies TEMP + low byte into the register in one clock cycle.
- **16-bit read: low byte first, then high byte.** Reading the low byte copies the high byte into TEMP.
- **Exception:** *reading* OCR1A/B does **not** use TEMP (OCR1x is only written, never auto-updated). Still good practice to read low byte first. Writing OCR1x **must** go through TEMP (H first), since all 16 bits are compared continuously.
- If both main code and an ISR use the temporary register, **disable interrupts around 16-bit accesses** (save/restore SREG around the two-byte access) or the result is corrupted.
- 15.3.1: if writing several 16-bit registers with the same high byte, the high byte need only be written once.
- TCNT1H access is indirect: reads/writes of the TCNT1H I/O location hit TEMP, which is loaded on TCNT1L read and committed on TCNT1L write. This makes the full 16-bit counter readable/writable in one effective clock cycle via two byte ops.
- **CTC temp behavior / TOP caveat:** OCR1A is double buffered in PWM modes but **not** in CTC/Normal. ICR1 is never double buffered.
- C code: compiler handles 16-bit access (`TCNT1 = 0x1FF;`).

## Clock Sources

- Internal via prescaler, or external clock on **T1** pin, selected by CS12:0 in TCCR1B.
- CS12:0 = 0 → timer stopped; TCNT1 still accessible by CPU. A CPU write overrides (has priority over) all counter clear/count operations.

| CS12 | CS11 | CS10 | Description |
|---|---|---|---|
| 0 | 0 | 0 | No clock source (Timer/Counter stopped) |
| 0 | 0 | 1 | clk_I/O/1 (no prescaling) |
| 0 | 1 | 0 | clk_I/O/8 |
| 0 | 1 | 1 | clk_I/O/64 |
| 1 | 0 | 0 | clk_I/O/256 |
| 1 | 0 | 1 | clk_I/O/1024 |
| 1 | 1 | 0 | External clock on T1 pin, falling edge |
| 1 | 1 | 1 | External clock on T1 pin, rising edge |

External-pin mode: T1 transitions clock the counter even if the pin is configured as output (software-controllable counting).

## Counter Unit

Programmable 16-bit bidirectional counter. Internal signals: Count (±1), Direction, Clear, clk_T1, TOP, BOTTOM. Depends on mode, the counter is cleared/incremented/decremented at each timer clock clk_T1. TOV1 is set per the WGM13:0 mode (see WGM table below).

## Input Capture Unit

- On a matching edge on **ICP1** (or analog comparator output ACO, selected via ACSR.ACIC), TCNT1 is copied into **ICR1**; flag **ICF1** is set in the same system clock. If ICIE1=1, ICF1 generates an interrupt. ICF1 auto-clears on ISR execution or by writing a logic 1 to it.
- Read ICR1: low byte first (loads TEMP), then high byte.
- **ICR1 is writable only in modes that use ICR1 as TOP** (WGM13:0 = 8, 10, 12, 14), and WGM bits must be set before writing TOP. High byte to ICR1H first, then ICR1L.
- **ACIC:** changing trigger source (ACSR.ACIC) can itself trigger a capture — clear ICF1 after changing.
- **Noise canceler (ICNC1 = 1):** input monitored over 4 samples, all 4 must be equal to change the output; adds 4 system clock cycles of delay. Uses system clock, unaffected by prescaler.
- **Edge select (ICES1):** 0 = falling edge, 1 = rising edge triggers capture.
- When ICR1 defines TOP (modes 8, 10, 12, 14), ICP1 is disconnected and input capture is disabled.
- Input capture pin/comparator input are always enabled **unless** the mode uses ICR1 for TOP.
- Software capture possible by toggling the ICP1 pin port.
- Usage caveats: read ICR1 ASAP in the ISR (next event overwrites it); don't use capture while actively changing TOP; duty-cycle measurement needs edge flip + manual ICF1 clear after each capture (not needed for frequency-only measurement).

## Output Compare Units

- 16-bit comparator continuously compares TCNT1 with OCR1x. Match sets **OCF1x** at the next timer clock cycle; OCF1x with OCIE1x=1 generates an interrupt; flag auto-clears on ISR or by writing logic 1.
- **Double buffered** OCR1x in all 12 PWM modes; buffering disabled in Normal and CTC. Buffer update synchronizes to TOP or BOTTOM (per WGM table) to prevent glitchy, non-symmetrical pulses.
- OCR1x content changes only by CPU write (via TEMP, H first). Compare unit A can define TOP in some modes; when OCR1A is TOP, OCR1A can't generate PWM output, but TOP is double buffered (writable at runtime). ICR1 as TOP frees OCR1A for PWM output but is not buffered.
- **FOC1x (force output compare):** in non-PWM modes, writing 1 to FOC1A/B forces an immediate compare match on the waveform unit; OC1x pin updates per COM1x1:0, but no OCF1x flag is set and the timer is not cleared.
- **Compare match blocking by TCNT1 write:** any CPU write to TCNT1 blocks compare matches in the next timer clock cycle, even when the timer is stopped. Lets you initialize OCR1x == TCNT1 without triggering an interrupt. Do not write TCNT1 == TOP in variable-TOP PWM modes (match ignored, counter runs to 0xFFFF); do not write TCNT1 == BOTTOM while downcounting.
- COM1x1:0 bits are **not** double buffered; changes take effect immediately (first compare match after write).
- Set OC1x config **before** setting the DDR bit to output; OC1x register value survives mode changes.

### Compare Match Output Unit (COM1x1:0)

COM1x1:0 defines the OC1x state at the next compare match and controls the OC1x pin output source. OC1x overrides normal port function when any COM bit is set, but DDR_OC1x must still be 1 for the pin to drive. COM bits have no effect on the input capture unit. On system reset OC1x = 0.

**Table 15-2 — non-PWM (Normal, CTC):**

| COM1x1 | COM1x0 | Description |
|---|---|---|
| 0 | 0 | Normal port operation, OC1x disconnected |
| 0 | 1 | Toggle OC1x on compare match |
| 1 | 0 | Clear OC1x on compare match (low level) |
| 1 | 1 | Set OC1x on compare match (high level) |

**Table 15-3 — Fast PWM:**

| COM1x1 | COM1x0 | Description |
|---|---|---|
| 0 | 0 | Normal port operation, OC1x disconnected |
| 0 | 1 | WGM13:0 = 14/15: Toggle OC1A on compare match, OC1B disconnected. All other WGM settings: normal port operation, both disconnected |
| 1 | 0 | Clear OC1x on compare match, set at BOTTOM (non-inverting mode) |
| 1 | 1 | Set OC1x on compare match, clear at BOTTOM (inverting mode) |

Special case: OCR1x == TOP with COM1x1 = 1 → compare match ignored, but set/clear still done at BOTTOM.

**Table 15-4 — Phase correct & phase/frequency correct PWM:**

| COM1x1 | COM1x0 | Description |
|---|---|---|
| 0 | 0 | Normal port operation, OC1x disconnected |
| 0 | 1 | WGM13:0 = 9/11: Toggle OC1A on compare match, OC1B disconnected. All other WGM settings: normal port operation, both disconnected |
| 1 | 0 | Clear OC1x on compare match when up-counting; set on compare match when down-counting |
| 1 | 1 | Set OC1x on compare match when up-counting; clear on compare match when down-counting |

Special case: OCR1x == TOP with COM1x1 = 1 (see §15.9.4).

## Modes of Operation (WGM13:0)

Mode defined by WGM13:0 (TCCR1B bits 4:3 = WGM13:2, TCCR1A bits 1:0 = WGM11:0). WGM bits control counting sequence; COM bits don't affect counting.

### Table 15-5 — Waveform Generation Mode Bit Description

| Mode | WGM13 | WGM12 | WGM11 | WGM10 | Mode of Operation | TOP | Update of OCR1x at | TOV1 Flag Set on |
|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 0 | 0 | 0 | Normal | 0xFFFF | Immediate | MAX |
| 1 | 0 | 0 | 0 | 1 | PWM, Phase Correct, 8-bit | 0x00FF | TOP | BOTTOM |
| 2 | 0 | 0 | 1 | 0 | PWM, Phase Correct, 9-bit | 0x01FF | TOP | BOTTOM |
| 3 | 0 | 0 | 1 | 1 | PWM, Phase Correct, 10-bit | 0x03FF | TOP | BOTTOM |
| 4 | 0 | 1 | 0 | 0 | CTC | OCR1A | Immediate | MAX |
| 5 | 0 | 1 | 0 | 1 | Fast PWM, 8-bit | 0x00FF | BOTTOM | TOP |
| 6 | 0 | 1 | 1 | 0 | Fast PWM, 9-bit | 0x01FF | BOTTOM | TOP |
| 7 | 0 | 1 | 1 | 1 | Fast PWM, 10-bit | 0x03FF | BOTTOM | TOP |
| 8 | 1 | 0 | 0 | 0 | PWM, Phase and Frequency Correct | ICR1 | BOTTOM | BOTTOM |
| 9 | 1 | 0 | 0 | 1 | PWM, Phase and Frequency Correct | OCR1A | BOTTOM | BOTTOM |
| 10 | 1 | 0 | 1 | 0 | PWM, Phase Correct | ICR1 | TOP | BOTTOM |
| 11 | 1 | 0 | 1 | 1 | PWM, Phase Correct | OCR1A | TOP | BOTTOM |
| 12 | 1 | 1 | 0 | 0 | CTC | ICR1 | Immediate | MAX |
| 13 | 1 | 1 | 0 | 1 | (Reserved) | – | – | – |
| 14 | 1 | 1 | 1 | 0 | Fast PWM | ICR1 | BOTTOM | TOP |
| 15 | 1 | 1 | 1 | 1 | Fast PWM | OCR1A | BOTTOM | TOP |

(CTC1 / PWM11:0 names obsolete; use WGM12:0.)

### Normal Mode (WGM13:0 = 0)

- Always counts up, no clear; overruns 0xFFFF → 0x0000. TOV1 set in the same timer clock TCNT1 becomes zero (behaves like a set-only 17th bit; extend resolution in software with the overflow ISR).
- No special cases; TCNT1 writable anytime. Input capture OK if event interval < counter resolution (else use overflow ISR/prescaler). Output-compare waveform generation not recommended (CPU-heavy).

### CTC Mode (WGM13:0 = 4, 12)

- Counter cleared when TCNT1 matches OCR1A (mode 4) or ICR1 (mode 12); OCR1A/ICR1 define TOP and resolution.
- **No double buffering:** if new TOP < current TCNT1, the compare match is missed and the counter must wrap through 0xFFFF first. For runtime TOP changes prefer Fast PWM mode 15 (buffered OCR1A).
- Interrupt at TOP via OCF1A or ICF1 depending on the TOP register.
- Toggle OC1A each compare match (COM1A1:0 = 1) gives max frequency f_OC1A = f_clk_I/O/2 at OCR1A = 0.
- Frequency: **f_OCnA = f_clk_I/O / (2 · N · (1 + OCRnA))** (N = prescaler 1/8/64/256/1024).
- TOV1 set when counter goes MAX → 0x0000 (same as Normal).

### Fast PWM (WGM13:0 = 5, 6, 7, 14, 15)

- Single-slope: counts BOTTOM → TOP, then clears to BOTTOM at the next timer clock.
- Non-inverting (COM1x1:0 = 2): OC1x cleared on compare match, set at BOTTOM. Inverting (= 3): set on compare match, cleared at BOTTOM.
- Resolution: fixed 8/9/10-bit or ICR1/OCR1A-defined; min 2-bit (TOP = 0x0003), max 16-bit (TOP = MAX). R_FPWM = log(TOP + 1) / log(2).
- Timing diagram: TCNT1 histogram rises to TOP then snaps to 0; marks on slopes are compare matches; TOV1/OC1A/ICF1 flags and OCR1x updates occur on TOP; inverting and non-inverting outputs shown.
- **TOV1 set when counter reaches TOP.** When OCR1A or ICR1 defines TOP, OC1A or ICF1 is also set in the same timer clock cycle as TOV1.
- New TOP must be ≥ all compare register values, else compare match never occurs. With fixed TOP, unused OCR1x bits are masked to zero on write.
- **ICR1 vs OCR1A as TOP:** ICR1 is *not* double buffered (changing it low while running can miss TOP match → wrap via 0xFFFF); OCR1A *is* double buffered, writable anytime, latched into the compare register at the timer clock when TCNT1 matches TOP (same cycle TCNT1 is cleared and TOV1 set). Use ICR1 for fixed TOP (frees OC1A); use OCR1A when actively changing frequency.
- Frequency: **f_OCnxPWM = f_clk_I/O / (N · (1 + TOP))**.
- Extremes: OCR1x = BOTTOM → narrow spike each TOP+1 timer clocks; OCR1x = TOP → constant high/low (per polarity).
- Toggle mode: COM1A1:0 = 1 with OCR1A as TOP (WGM15) gives 50%-duty square wave, max f_clk_I/O/2 at OCR1A = 0 (like CTC toggle but buffered).

### Phase Correct PWM (WGM13:0 = 1, 2, 3, 10, 11)

- Dual-slope: counts BOTTOM → TOP → BOTTOM; TCNT1 equals TOP for one timer clock. Lower max frequency than Fast PWM; symmetric output preferred for motor control.
- Non-inverting: OC1x cleared on compare match while up-counting, set on compare match while down-counting (inverting = opposite).
- Resolution: fixed 8/9/10-bit or ICR1/OCR1A; min 2-bit, max 16-bit. R_PCPWM = log(TOP + 1) / log(2).
- Timing diagram: TCNT1 triangle; TOV1 set at BOTTOM; OCR1x/TOP updates, OC1A and ICF1 flags at TOP.
- **TOV1 set when counter reaches BOTTOM.** With OCR1A/ICR1 as TOP, OC1A/ICF1 set at TOP in the same cycle the double buffer values are latched.
- Changing TOP while running can make output unsymmetrical: falling slope determined by previous TOP, rising slope by new TOP. **Use phase & frequency correct mode instead when changing TOP at runtime.**
- With fixed TOP the two dual-slope modes are practically identical.
- New TOP must be ≥ all compare values. Fixed TOP: unused OCR1x bits masked on write.
- Frequency: **f_OCnxPCPWM = f_clk_I/O / (2 · N · TOP)**.
- Extremes: OCR1x = BOTTOM → continuously low; OCR1x = TOP → continuously high (non-inverting; inverted = opposite). OCR1A as TOP (mode 11) + COM1A1:0 = 1 → 50% duty toggle.

### Phase and Frequency Correct PWM (WGM13:0 = 8, 9)

- Dual-slope like phase correct; TOP only from ICR1 (mode 8) or OCR1A (mode 9). TCNT1 = TOP for one timer clock.
- Key difference: **OCR1x buffer updated at BOTTOM** → rising and falling slopes always equal → symmetrical, frequency-correct output even when TOP changes at runtime.
- Resolution: ICR1/OCR1A-defined only; min 2-bit, max 16-bit. R_PFCPWM = log(TOP + 1) / log(2).
- Timing diagram: TCNT1 triangle; **TOV1 set at BOTTOM** in the same cycle OCR1x buffers are updated; OC1A/ICF1 flags set at TOP.
- Same COM rules as phase correct (Table 15-4). Same frequency formula: **f_OCnxPFCPWM = f_clk_I/O / (2 · N · TOP)**.
- New TOP ≥ all compare values required. Extremes: OCR1x = BOTTOM → low; OCR1x = TOP → high (non-inverting). OCR1A as TOP (mode 9) + COM1A1:0 = 1 → 50% duty toggle.

### General Timing Diagram Notes (§15.10)

- Timer is synchronous; clk_T1 shown as clock enable. OCF1x set in the timer clock cycle after TCNT1 passes OCRnx (with prescaler, events happen on clk_T1 edges).
- Near TOP (CTC/Fast PWM): TCNT1 goes TOP-1 → TOP → BOTTOM → BOTTOM+1; TOV1 (Fast PWM) and ICF1 (if ICR1 used as TOP) set at TOP; OCR1x updated at TOP (old → new value visible from the next period).
- For phase & frequency correct and modes setting TOV1 at BOTTOM: swap TOP↔BOTTOM, TOP-1↔BOTTOM+1 etc.

## Registers

### TCCR1A — Timer/Counter1 Control Register A (0x80), init 0x00

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | COM1A1 | COM1A0 | COM1B1 | COM1B0 | – | – | WGM11 | WGM10 |
| R/W | R/W | R/W | R/W | R/W | R | R | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

COM1x1:0 control OC1x behavior (Tables 15-2/3/4 above); setting any COM bit overrides normal port function of the OC1x pin. WGM11:0 combine with WGM13:2 (TCCR1B) for Table 15-5.

### TCCR1B — Timer/Counter1 Control Register B (0x81), init 0x00

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | ICNC1 | ICES1 | – | WGM13 | WGM12 | CS12 | CS11 | CS10 |
| R/W | R/W | R/W | R | R/W | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- **ICNC1:** 1 = noise canceler on (4 equal samples required; +4 osc cycles delay).
- **ICES1:** 0 = falling edge, 1 = rising edge capture trigger. Capture copies TCNT1 → ICR1, sets ICF1.
- Bit 5 reserved, must be written 0.
- WGM13:2 = waveform mode (with WGM11:0). CS12:0 = clock select (table above).

### TCCR1C — Timer/Counter1 Control Register C (0x82), init 0x00

| Bit | 7 | 6 | 5..0 |
|---|---|---|---|
| Name | FOC1A | FOC1B | Reserved (read 0) |
| R/W | R/W | R/W | R |
| Init | 0 | 0 | 0 |

FOC1A/FOC1B active only in non-PWM modes; strobes forcing immediate compare match per COM1x1:0; no interrupt, no CTC timer clear; always read as zero.

### TCNT1H / TCNT1L — Counter (0x85 / 0x84), init 0x0000

| Byte | Addr | Bits | R/W | Init |
|---|---|---|---|---|
| TCNT1H | 0x85 | TCNT1[15:8] | R/W (via TEMP) | 0 |
| TCNT1L | 0x84 | TCNT1[7:0] | R/W | 0 |

Modifying TCNT1 while running risks missing a compare match; writing TCNT1 blocks compare matches on the following timer clock for all compare units.

### OCR1AH / OCR1AL — Output Compare Register 1 A (0x89 / 0x88), init 0x0000

16-bit value continuously compared with TCNT1; match can interrupt or drive OC1A waveform. Write via TEMP (H first). Bits 15:0, R/W, init 0.

### OCR1BH / OCR1BL — Output Compare Register 1 B (0x8B / 0x8A), init 0x0000

Same as OCR1A, for channel B / OC1B. Bits 15:0, R/W, init 0.

### ICR1H / ICR1L — Input Capture Register 1 (0x87 / 0x86), init 0x0000

Updated with TCNT1 on each capture event on ICP1 (or analog comparator output for Timer1); can define TOP in modes 8/10/12/14. Read via TEMP (L first). Bits 15:0, R/W, init 0.

### TIMSK1 — Timer/Counter1 Interrupt Mask Register (0x6F), init 0x00

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | – | – | ICIE1 | – | – | OCIE1B | OCIE1A | TOIE1 |
| R/W | R | R | R/W | R | R | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

Each bit = 1 (+ global I-flag) enables the corresponding interrupt when the matching TIFR1 flag is set.

### TIFR1 — Timer/Counter1 Interrupt Flag Register (0x16, data-space 0x36), init 0x00

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | – | – | ICF1 | – | – | OCF1B | OCF1A | TOV1 |
| R/W | R | R | R/W | R | R | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- **ICF1:** set on capture event (also when ICR1 is TOP, at TOP); cleared by ISR or write-1.
- **OCF1B/OCF1A:** set in the timer clock cycle after TCNT1 matches OCR1B/OCR1A; not set by FOC1x strobes; cleared by ISR or write-1.
- **TOV1:** set per WGM mode (overflow in Normal/CTC; TOP in Fast PWM; BOTTOM in dual-slope PWM — see Table 15-5); cleared by ISR or write-1.

## Interrupt / Flag Summary

| Source | Flag | Enable bit | Vector |
|---|---|---|---|
| Input capture | ICF1 | ICIE1 | TIMER1 CAPT (TIM1_CAPT, 0x0016) |
| Compare A match | OCF1A | OCIE1A | TIMER1 COMPA (TIM1_COMPA, 0x0018) |
| Compare B match | OCF1B | OCIE1B | TIMER1 COMPB (TIM1_COMPB, 0x001A) |
| Overflow | TOV1 | TOIE1 | TIMER1 OVF (TIM1_OVF, 0x001C) |

## Formulas Recap (N = prescaler: 1, 8, 64, 256, 1024)

| Mode | Frequency |
|---|---|
| Fast PWM | f = f_clk_I/O / (N · (1 + TOP)) |
| Phase Correct PWM | f = f_clk_I/O / (2 · N · TOP) |
| Phase & Freq Correct PWM | f = f_clk_I/O / (2 · N · TOP) |
| CTC (toggle OC1A) | f = f_clk_I/O / (2 · N · (1 + OCRnA)) |
| Resolution (PWM) | R = log(TOP + 1) / log(2), TOP ≥ 0x0003, ≤ 0xFFFF |