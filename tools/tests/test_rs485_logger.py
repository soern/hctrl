"""
Tests for tools/rs485_logger.py packet decoding.

Focus: the temperature scaling per packet type. The two sensor packets do NOT
share units, which is easy to get wrong in one direction or the other:

  0xA5  1-Wire (DS18x20/DS18S20)  -> 0.1 degC
        firmware/lib/1wire/ds18x20.c:  *temperature = (temp * 10) >> 4;
  0xA6  BME280                    -> 1/16 degC
        firmware/lib/bme280/bme280.c:  *temp = (int16_t)((t * 16) / 100);

ow_temp.c puts the ds18x20 value straight into pkt.data[i] without rescaling,
so whatever the sensor returns is what goes on the wire.

Regression covered: the logger used to divide 0xA5 by 16 as well, which read
every 1-Wire temperature 1.6x low (22.6 degC shown as 14.1).
"""

import importlib.util
import os

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
LOGGER = os.path.join(TOOLS, "rs485_logger.py")


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


log = _load("rs485_logger", LOGGER)

PREAMBLE = 0xAA


def build(pid, ptype, body):
    """Assemble a complete packet with a valid CRC (crc byte counted as 0)."""
    pkt = bytearray([PREAMBLE, pid, ptype, 0]) + bytes(body)
    pkt[3] = log.crc8(pkt[:3] + bytes([0]) + pkt[4:])
    return bytes(pkt)


def temp_pkt(pid, temps):
    """0xA5: fixed 21 bytes = hdr + len + int16[8]."""
    body = bytearray([len(temps)])
    for t in temps:
        body += bytes([t & 0xFF, (t >> 8) & 0xFF])
    body += bytes(16 - 2 * len(temps))
    assert len(body) == 17, len(body)
    return build(pid, 0xA5, body)


# --- 0xA5: 1-Wire, 0.1 degC -------------------------------------------------

def test_1wire_temperature_is_divided_by_ten():
    """226 (0.1 degC) is 22.6 degC, not 14.1."""
    out = log.decode(temp_pkt(0x23, [226]))
    assert "+22.60C" in out, out


def test_1wire_negative_temperature():
    """-50 (0.1 degC) is -5.0 degC. Sign extension has to survive."""
    out = log.decode(temp_pkt(0x23, [-50]))
    assert "-5.00C" in out, out


def test_1wire_subzero_rounds_through_zero():
    """-5 -> -0.5 degC, and +5 -> +0.5 degC. Guards the sign flip."""
    assert "-0.50C" in log.decode(temp_pkt(0x23, [-5]))
    assert "+0.50C" in log.decode(temp_pkt(0x23, [5]))


def test_1wire_multiple_sensors_all_scaled():
    """Every slot uses 0.1, not just the first."""
    out = log.decode(temp_pkt(0xb0, [226, -50, 0, 300]))
    assert "+22.60C" in out and "-5.00C" in out and "+30.00C" in out
    assert "+0.00C" in out


def test_1wire_zero_means_zero():
    """0 is a valid reading; only 0xFFFF marks a failed read."""
    out = log.decode(temp_pkt(0xba, [0]))
    assert "+0.00C" in out, out


def test_1wire_not_scaled_by_sixteen():
    """Explicit regression: the old /16 output must not reappear."""
    out = log.decode(temp_pkt(0x23, [226]))
    assert "+14.13C" not in out, out


# --- 0xA6: BME280, 1/16 degC (must stay 1/16) -------------------------------

def test_bme280_temperature_stays_divided_by_sixteen():
    """362 (1/16 degC) is 22.625 degC, formatted +22.62 (%.2f rounds half to
    even). If someone 'fixes' this to /10 too, every BME280 node reads 1.6x
    high."""
    body = bytearray([313 & 0xFF, (313 >> 8) & 0xFF,      # hum  0.1 %RH
                      10250 & 0xFF, (10250 >> 8) & 0xFF,  # pres 0.1 hPa
                      362 & 0xFF, (362 >> 8) & 0xFF])     # temp 1/16 degC
    out = log.decode(build(0xf1, 0xA6, body))
    assert "temp=+22.62C" in out, out
    assert "hum=313" in out and "pres=10250" in out


def test_the_two_types_differ_for_the_same_raw_value():
    """Same raw 226 must decode differently per type - that is the whole bug:
    0xA5 is 0.1 degC (22.6), 0xA6 is 1/16 degC (14.125 -> +14.12)."""
    a5 = log.decode(temp_pkt(0x23, [226]))
    body = bytearray([0, 0, 0, 0, 226 & 0xFF, (226 >> 8) & 0xFF])
    a6 = log.decode(build(0xf1, 0xA6, body))
    assert "+22.60C" in a5
    assert "+14.12C" in a6


# --- sanity -----------------------------------------------------------------

def test_packet_crc_is_valid():
    pkt = temp_pkt(0x23, [226])
    assert len(pkt) == log.FIXED_LEN[0xA5] == 21
    assert pkt[3] == log.crc8(pkt[:3] + bytes([0]) + pkt[4:])


def test_sensor_count_is_reported():
    assert "sensors=2" in log.decode(temp_pkt(0x23, [226, 300]))
