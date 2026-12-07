# ATmega328P — Timer/Counter0, Prescalers, and Timer/Counter2

> **Source PDF:** `~/tmp/Atmel-7810-Automotive-Microcontrollers-ATmega328P_Datasheet.pdf` (Atmel/Microchip ATmega328P datasheet, doc id 7810D–AVR–01/15)

Source: Atmel ATmega328P datasheet 7810D–AVR–01/15. Chapters covered: **14** (8-bit Timer/Counter0 with PWM, pp. 74–88), **16** (Timer/Counter0 and Timer/Counter1 Prescalers, pp. 114–115), **17** (8-bit Timer/Counter2 with PWM and Asynchronous Operation, pp. 116–134).

---

## 1. Timer/Counter0 (8-bit, two compare channels, PWM)

General-purpose 8-bit timer with two independent output compare units (OCR0A/OCR0B), double-buffered in PWM modes, clear-on-compare (auto reload), glitch-free phase-correct PWM, frequency generator. Interrupts: TOV0, OCF0A, OCF0B. Enabled by clearing PRTIM0 (PRR) bit.

Definitions: BOTTOM = 0x00, MAX = 0xFF, TOP = 0xFF or OCR0A (mode-dependent).

### 1.1 Clock sources & counter unit

- Clocked internally via prescaler, or externally on the **T0 pin** (= PD4, shared with XCK/PCINT20). Selected by **CS02:0** in TCCR0B. CS02:0 = 0 → timer stopped. clkT0 is the timer clock.
- CPU write to TCNT0 has priority over all count/clear operations.
- Counting sequence set by WGM01:0 (TCCR0A) + WGM02 (TCCR0B).

### 1.2 Output compare unit

- 8-bit comparator: TCNT0 == OCR0x → sets OCF0x at next timer clock cycle; interrupt if enabled; flag auto-cleared by ISR or by writing logic 1 to the flag bit.
- OCR0x **double buffered in all PWM modes** (updates synced to TOP or BOTTOM → glitch-free). Double buffering **disabled in Normal and CTC modes**.
- **FOC0x** (Force Output Compare, TCCR0B strobes): non-PWM modes only; forces immediate compare-match action on OC0x pin without setting flag or clearing timer. Always reads 0.
- **Any CPU write to TCNT0 blocks a compare match on the next timer clock cycle**, even with timer stopped (useful for glitch-free init). Don't write TCNT0 == OCR0x (misses match); don't write BOTTOM while down-counting.
- Set up OC0x via COM/FOC **before** setting the DDR bit; COM0x1:0 bits are **not double buffered** — changes take effect immediately.

### 1.3 Compare Match Output Unit (COM0x1:0)

- COM0x1:0 defines OC0x state at next compare match **and** overrides the general port function of the pin when any bit is set. Pin direction still controlled by DDR (DDR_OC0x must be output to see the value). Override is independent of waveform mode.
- OC0x internal register resets to 0 on system reset.
- COM change takes effect at the first compare match after writing (immediate in non-PWM modes via FOC0x strobe).

**Non-PWM modes (Normal/CTC)** — COM0A1:0 and COM0B1:0:

| COM0x1 | COM0x0 | Action |
|---|---|---|
| 0 | 0 | Normal port operation, OC0x disconnected |
| 0 | 1 | Toggle OC0x on compare match |
| 1 | 0 | Clear OC0x on compare match |
| 1 | 1 | Set OC0x on compare match |

**Fast PWM mode** — COM0A1:0:

| COM0A1 | COM0A0 | Action |
|---|---|---|
| 0 | 0 | Normal port operation, OC0A disconnected |
| 0 | 1 | WGM02=0: disconnected; WGM02=1: toggle OC0A on compare match |
| 1 | 0 | Clear OC0A on compare match, set at BOTTOM (non-inverting) |
| 1 | 1 | Set OC0A on compare match, clear at BOTTOM (inverting) |

Fast PWM COM0B1:0: same as above except 01 = **Reserved** (no toggle for OC0B). Special case: OCR0x == TOP with COM0x1 set → compare match ignored, set/clear done at BOTTOM.

**Phase Correct PWM** — COM0A1:0:

| COM0A1 | COM0A0 | Action |
|---|---|---|
| 0 | 0 | Normal port operation, OC0A disconnected |
| 0 | 1 | WGM02=0: disconnected; WGM02=1: toggle OC0A on compare match |
| 1 | 0 | Clear OC0A on compare match when up-counting; set when down-counting |
| 1 | 1 | Set OC0A on compare match when up-counting; clear when down-counting |

Phase Correct COM0B1:0: same except 01 = **Reserved**. Special case: OCR0x == TOP with COM0x1 set → compare ignored, set/clear done at TOP.

### 1.4 Modes of operation (WGM02:0)

| Mode | WGM02 | WGM01 | WGM00 | TOP | OCRx update at | TOV flag set on |
|---|---|---|---|---|---|---|
| Normal | 0 | 0 | 0 | 0xFF | Immediate | MAX |
| PWM, Phase Correct | 0 | 0 | 1 | 0xFF | TOP | BOTTOM |
| CTC (OCR0A) | 0 | 1 | 0 | OCR0A | Immediate | MAX |
| Fast PWM | 0 | 1 | 1 | 0xFF | BOTTOM | MAX |
| Reserved | 1 | 0 | 0 | – | – | – |
| PWM, Phase Correct | 1 | 0 | 1 | OCR0A | TOP | BOTTOM |
| Reserved | 1 | 1 | 0 | – | – | – |
| Fast PWM | 1 | 1 | 1 | OCR0A | BOTTOM | TOP |

- **Normal** (WGM0=0): counts up, wraps 0xFF→0x00; TOV0 set in the cycle TCNT0 becomes 0 (acts as a ninth bit, set-only). New counter values can be written anytime.
- **CTC** (WGM02:0=2): counter cleared when TCNT0 == OCR0A; OCR0A = TOP. No double buffering — writing a new TOP lower than current TCNT0 can miss the match (counter runs to 0xFF and wraps first). Toggle via COM0A1:0=1.
- **Fast PWM** (WGM02:0=3 or 7): single-slope, BOTTOM→TOP, cleared at next timer clock after reaching TOP. Non-inverting (COM=2): clear on compare match, set at BOTTOM; inverting (COM=3): set on match, clear at BOTTOM. TOV0 set when counter reaches TOP (mode 7) / MAX (mode 3, TOP=0xFF). OCR0A==BOTTOM → narrow spike each MAX+1 clocks; OCR0A==MAX → constant high/low. Toggle mode (COM=1) gives 50% square wave, double-buffered.
- **Phase Correct PWM** (WGM02:0=1 or 5): dual-slope, BOTTOM→TOP→BOTTOM; TCNT0 equals TOP for one timer clock cycle. Non-inverting: clear on up-count match, set on down-count match. TOV0 set at BOTTOM. OCR0A==BOTTOM → constantly low; ==MAX → constantly high (non-inverting; inverted → opposite). A compare-less transition can occur at start of a period to guarantee symmetry around BOTTOM (when OCR changes from MAX, or when the timer starts above OCR and misses the up-count match).

### 1.5 Frequency formulas

- **CTC / toggle**: `f_OCnx = f_clk_I/O / (2 · N · (1 + OCRnx))`, N = prescaler (1, 8, 64, 256, 1024). Max f = f_clk_I/O/2 when OCRnx = 0.
- **Fast PWM**: `f_OCnxPWM = f_clk_I/O / (N · 256)`
- **Phase Correct PWM**: `f_OCnxPCPWM = f_clk_I/O / (N · 510)`

### 1.6 Timing diagrams (described in text)

- Basic (no prescale): counter increments each clkT0; TOV0 pulses one timer-clock period at MAX→BOTTOM wrap (except phase-correct mode).
- With prescaler: same sequence; clkT0 is a clock-enable derived from clkI/O/N.
- **OCF0x set** (all modes; OCF0A in all except CTC and Fast-PWM-with-OCR0A-as-TOP): flag set on the timer clock cycle after TCNT0 passes OCRnx (TCNT0 == OCRnx).
- **CTC / Fast PWM with OCR0A as TOP**: OCF0A and the counter clear to BOTTOM occur simultaneously at TOP.

### 1.7 Timer/Counter0 registers

**TCCR0A** — addr 0x24 (IO 0x44), initial 0x00:

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | COM0A1 | COM0A0 | COM0B1 | COM0B0 | – | – | WGM01 | WGM00 |
| R/W | R/W | R/W | R/W | R/W | R | R | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

**TCCR0B** — addr 0x25 (IO 0x45), initial 0x00:

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | FOC0A | FOC0B | – | – | WGM02 | CS02 | CS01 | CS00 |
| R/W | W | W | R | R | R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- FOC0A/FOC0B: write-only strobes, active in non-PWM modes only; must write 0 when in PWM mode; no interrupt, no timer clear; always read 0.

**Clock Select CS02:0 (TCCR0B bits 2:0):**

| CS02 | CS01 | CS00 | Clock source |
|---|---|---|---|
| 0 | 0 | 0 | No clock source (timer stopped) |
| 0 | 0 | 1 | clkI/O (no prescaling) |
| 0 | 1 | 0 | clkI/O/8 |
| 0 | 1 | 1 | clkI/O/64 |
| 1 | 0 | 0 | clkI/O/256 |
| 1 | 0 | 1 | clkI/O/1024 |
| 1 | 1 | 0 | External clock on T0 pin, falling edge |
| 1 | 1 | 1 | External clock on T0 pin, rising edge |

External-pin modes: T0 transitions clock the counter even if the pin is configured as output (software-controllable counting).

**TCNT0** — 0x26 (0x46), R/W, init 0x00. Counter. Writing blocks compare match next timer clock.
**OCR0A** — 0x27 (0x47), R/W, init 0x00. Compare value A.
**OCR0B** — 0x28 (0x48), R/W, init 0x00. Compare value B.

**TIMSK0** — 0x6E (IO –), initial 0x00; bits 7:3 reserved (read 0):

| Bit | 2 | 1 | 0 |
|---|---|---|---|
| Name | OCIE0B | OCIE0A | TOIE0 |
| R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 |

**TIFR0** — 0x15 (0x35), initial 0x00; bits 7:3 reserved:

| Bit | 2 | 1 | 0 |
|---|---|---|---|
| Name | OCF0B | OCF0A | TOV0 |
| R/W | R/W (write 1 to clear) | R/W | R/W |
| Init | 0 | 0 | 0 |

Flags cleared by hardware on ISR execution or by writing logic 1.

---

## 2. Timer/Counter0 and Timer/Counter1 Prescalers (shared module)

TCNT0 and TCNT1 share the same 10-bit prescaler but can have independent CS settings.

### 2.1 Internal clock source

- CSn2:0 = 1 → direct system clock, max timer clock = fCLK_I/O.
- Other taps: fCLK_I/O/8, /64, /256, /1024.

### 2.2 Prescaler reset & artifacts

- Prescaler is **free-running**, independent of the clock select logic. First count after enabling a prescaled clock can take 1 to N+1 system clock cycles (N = divisor).
- Reset via GTCCR: **PSRSYNC** bit (resets both T/C0 and T/C1 prescalers) or **PSRASY** (resets TCNT2 prescaler). **TSM** bit holds the PSR bits asserted to halt timers for synchronized configuration; writing TSM=0 clears PSRASY/PSRSYNC in hardware and both timers start simultaneously.
- Caution: a prescaler reset affects **all** timers sharing it (resetting for TCNT0 also resets TCNT1's).

**GTCCR** — 0x23 (0x43), initial 0x00:

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | TSM | – | – | – | – | – | PSRASY | PSRSYNC |
| R/W | R/W | R | R | R | R | R | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

### 2.3 External clock source (T0/T1 pins)

- Pin sampled once per system clock cycle by synchronization logic, then edge detector: one clkTn pulse per rising edge (CSn2:0=7) or falling edge (CSn2:0=6).
- Edge detect adds **2.5–3.5 system clock cycles** of delay from pin edge to counter update.
- Enable/disable clock input only when pin has been stable ≥1 system clock cycle (avoid false pulses).
- External clock max frequency: each half period > 1 system clock; recommended **f_ext < fclk_I/O/2.5** (Nyquist = fclk_I/O/2 at 50% duty).
- **External clock cannot be prescaled.**

---

## 3. Timer/Counter2 (8-bit, PWM, asynchronous operation)

Single-channel 8-bit timer; clear on compare, glitch-free phase-correct PWM, frequency generator, 10-bit prescaler; interrupts TOV2, OCF2A, OCF2B; can be clocked from external 32.768 kHz crystal on TOSC1/TOSC2 independent of I/O clock (RTC use). Enabled by clearing PRTIM2.

### 3.1 Clock sources

- clkT2 = clkI/O by default. **ASSR.AS2 = 1** → clocked from the timer oscillator on TOSC1/TOSC2 (async). When AS2 set, TOSC1/TOSC2 disconnect from Port C; crystal oscillator optimized for 32.768 kHz.
- EXCLK (ASSR bit 6) = 1 → external clock applied to TOSC1 pin instead of crystal (crystal only runs when EXCLK = 0). Write EXCLK before selecting async mode.
- Prescaled taps for TCNT2: clkT2S/8, /32, /64, /128, /256, /1024, plus clkT2S itself and 0 (stop). clkT2S = source clock name. **PSRASY** resets the TCNT2 prescaler.

### 3.2 Counter / output compare units

Identical architecture to Timer/Counter0: 8-bit comparator on TCNT2 vs OCR2A/OCR2B, OCF2x flag next timer clock, double-buffered OCR2x in PWM modes only, FOC2x strobes in non-PWM modes, TCNT2 write blocks next compare match, COM2x1:0 not double buffered. (See §1.2–1.3 — same rules, "2" suffix.)

### 3.3 Modes of operation (WGM22:0) — same table as Timer/Counter0

| Mode | WGM22 | WGM21 | WGM20 | TOP | OCRx update at | TOV flag set on |
|---|---|---|---|---|---|---|
| Normal | 0 | 0 | 0 | 0xFF | Immediate | MAX |
| PWM, Phase Correct | 0 | 0 | 1 | 0xFF | TOP | BOTTOM |
| CTC (OCR2A) | 0 | 1 | 0 | OCR2A | Immediate | MAX |
| Fast PWM | 0 | 1 | 1 | 0xFF | BOTTOM | MAX |
| Reserved | 1 | 0 | 0 | – | – | – |
| PWM, Phase Correct | 1 | 0 | 1 | OCR2A | TOP | BOTTOM |
| Reserved | 1 | 1 | 0 | – | – | – |
| Fast PWM | 1 | 1 | 1 | OCR2A | BOTTOM | TOP |

COM2x1:0 tables: identical to §1.3 (non-PWM toggle/clear/set; Fast PWM 01 = reserved for OC2B; Phase Correct 01 = reserved for OC2B; special cases OCRx==TOP). Note TOV2 in PWM mode is set when TCNT2 changes counting direction at 0x00 (BOTTOM).

### 3.4 Frequency formulas

- CTC/toggle: `f_OC2x = f_clk_I/O / (2 · N · (1 + OCR2x))`, N ∈ {1, 8, 32, 64, 128, 256, 1024}. Max f = f_clk_I/O/2 with OCR2x = 0.
- Fast PWM: `f_OCnxPWM = f_clk_I/O / (N · 256)`
- Phase Correct PWM: `f_OCnxPCPWM = f_clk_I/O / (N · 510)`

### 3.5 Timing diagrams (text)

Same as §1.6; in async mode replace clkI/O with the timer oscillator clock. OCF2A set on TCNT2 == OCR2A (except CTC); in CTC the OCF2A set and TCNT2 clear coincide at TOP.

### 3.6 Asynchronous operation rules (§17.9)

- **Switching sync↔async may corrupt TCNT2, OCR2x, TCCR2x.** Safe procedure:
  1. Disable TCNT2 interrupts (clear OCIE2x, TOIE2).
  2. Set AS2 as desired.
  3. Write new values to TCNT2, OCR2x, TCCR2x.
  4. Switching to async: wait for TCN2UB, OCR2xUB, TCR2xUB busy flags to clear.
  5. Clear TCNT2 interrupt flags.
  6. Re-enable interrupts if needed.
- **CPU clock must be > 4× the oscillator (TOSC) frequency.**
- Writes to TCNT2/OCR2x/TCCR2x go to a **temporary register**, latched to the destination after **two positive edges of TOSC1**. Each of the five registers has its own temp register (writes don't interfere). Track with ASSR busy flags. **Don't write a new value while the corresponding UB flag is set** — the new value may corrupt and cause an unintended interrupt.
- **Sleep interaction:** after writing TCNT2/OCR2x/TCCR2x, wait for the UB flag to clear before entering power-save/ADC-noise-reduction sleep if TCNT2 should wake the device — otherwise the MCU sleeps before changes take effect, and a pending OCR write may prevent the compare interrupt and wake-up entirely.
- **Re-entering sleep after async wake-up:** re-entering within one TOSC1 cycle causes immediate re-trigger/multiple wake-ups. Safe algorithm: (a) write to TCCR2x/TCNT2/OCR2x, (b) wait for the busy flag to clear (guarantees ≥1 TOSC1 cycle elapsed), (c) sleep.
- The async 32.768 kHz oscillator **always runs** in async mode except power-down/standby; after power-up reset or wake from power-down/standby it can take up to **1 second** to stabilize — wait ≥1 s before using TCNT2; **all TCNT2 register contents are considered lost** after wake-up from power-down/standby.
- Wake-up from sleep on async timer: wake-up starts on the next timer clock cycle; after wake-up the MCU halts 4 cycles, runs the ISR, resumes after SLEEP.
- **Reading TCNT2 shortly after wake-up may give stale values** (synchronized to I/O clock on each rising TOSC1 edge; phase unpredictable). Recommended: write any value to OCR2x or TCCR2x, wait for its UB flag to clear, then read TCNT2.
- Async interrupt-flag synchronization takes **3 processor cycles + 1 timer cycle**; the timer is always advanced ≥1 before the ISR can read the counter. The OC2x pin changes on the timer clock, not synchronized to the processor clock.
- Read semantics: reading TCNT2 returns the actual counter value; reading OCR2A/OCR2B/TCCR2A/TCCR2B returns the value in the **temporary storage register**.

### 3.7 Timer/Counter2 registers

**TCCR2A** — 0xB0 (IO 0x30), initial 0x00:

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | COM2A1 | COM2A0 | COM2B1 | COM2B0 | – | – | WGM21 | WGM20 |
| R/W | R/W | R/W | R/W | R/W | R | R | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

**TCCR2B** — 0xB1 (0x31), initial 0x00:

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | FOC2A | FOC2B | – | – | WGM22 | CS22 | CS21 | CS20 |
| R/W | W | W | R | R | R | R/W | R/W | R/W |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

FOC2A/FOC2B: strobes, non-PWM modes only, no interrupt/timer clear, read 0. (Bits 4–3 read-only/reserved.)

**Clock Select CS22:0 (TCCR2B bits 2:0):**

| CS22 | CS21 | CS20 | Clock source |
|---|---|---|---|
| 0 | 0 | 0 | No clock source (timer stopped) |
| 0 | 0 | 1 | clkT2S (no prescaling) |
| 0 | 1 | 0 | clkT2S/8 |
| 0 | 1 | 1 | clkT2S/32 |
| 1 | 0 | 0 | clkT2S/64 |
| 1 | 0 | 1 | clkT2S/128 |
| 1 | 1 | 0 | clkT2S/256 |
| 1 | 1 | 1 | clkT2S/1024 |

(No external T2 clock options for TCNT2; async clock comes via ASSR.AS2.)

**TCNT2** — 0xB2 (0x32), R/W, init 0x00. **OCR2A** — 0xB3 (0x33), R/W, init 0x00. **OCR2B** — 0xB4 (0x34), R/W, init 0x00.

**TIMSK2** — 0x70 (IO –), init 0x00; bits 7:3 reserved:

| Bit | 2 | 1 | 0 |
|---|---|---|---|
| Name | OCIE2B | OCIE2A | TOIE2 |
| R/W | R/W | R/W | R/W |
| Init | 0 | 0 | 0 |

**TIFR2** — 0x17 (0x37), init 0x00; bits 7:3 reserved:

| Bit | 2 | 1 | 0 |
|---|---|---|---|
| Name | OCF2B | OCF2A | TOV2 |
| R/W | R/W (write 1 to clear) | R/W | R/W |
| Init | 0 | 0 | 0 |

**ASSR** — 0xB6 (0x36), init 0x00:

| Bit | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|---|
| Name | – (Res) | EXCLK | AS2 | TCN2UB | OCR2AUB | OCR2BUB | TCR2AUB | TCR2BUB |
| R/W | R | R/W | R/W | R | R | R | R | R |
| Init | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- EXCLK: enable external clock input on TOSC1 (instead of crystal); write before selecting async mode.
- AS2: 0 = clocked from clkI/O; 1 = clocked from TOSC1/TOSC2 crystal oscillator. Changing AS2 may corrupt TCNT2, OCR2A/B, TCCR2A/B.
- TCN2UB / OCR2AUB / OCR2BUB / TCR2AUB / TCR2BUB: update-busy flags, set while the corresponding async write is propagating (cleared by hardware after transfer from temp register on the second positive TOSC1 edge). Zero = ready for a new write.

**GTCCR** (see §2.2): for Timer/Counter2 the relevant bit is **PSRASY** (bit 1) — resets the TCNT2 prescaler; normally cleared immediately by hardware, but stays 1 until the prescaler is reset if written in async mode; not cleared by hardware if TSM is set.