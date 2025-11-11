#!/usr/bin/env python3

import ctypes as c
from enum import IntEnum
from typing import Final

hctrl_pre: Final = 0xAA

# source: https://v4.chriskrycho.com/2015/ctypes-structures-and-dll-exports.html
# Define the types we need.
class CtypesEnum(IntEnum):
    """A ctypes-compatible IntEnum superclass."""
    @classmethod
    def from_param(cls, obj):
        return int(obj)

class hctrl_type(c.c_uint8):
    ha_type_swstat           = 0x5a
    ha_type_temp             = 0xa5
    ha_type_temp_hum         = 0xa6

    ha_type_relais_stat      = 0xb5
    ha_type_relais_set       = 0xb2
    ha_type_dim_set          = 0xbd

    ha_type_dbg_str          = 0xf6
    ha_type_dbg              = 0xfc
    ha_type_dbg_echo_rq      = 0xfe
    ha_type_dbg_echo_reply   = 0xfa
    ha_type_ctrl_rst         = 0xc0

    ha_type_devinfo          = 0xD1
    # bootloader types
    ha_bl485_init            = 0xB1
    ha_bl485_boot            = 0xB7
    ha_bl485_error           = 0xBE
    ha_bl485_fill_page       = 0xBF
    ha_bl485_crc_page        = 0xBC

    def __repr__(self):
        # Create a dictionary of all class attributes
        constants = {name: value for name, value in self.__class__.__dict__.items() if isinstance(value, int)}

        # Check if the current instance's value matches any of the constants
        matches = [name for name, value in constants.items() if value == self.value]

        # Return the matching names or the default representation
        if matches:
            return f"{matches[0]}  ({hex(matches[0])})"
        return f"unknown {type(self)} type: {self.value}"


class hctrl_pkt_meta(c.Structure):
    def __repr__(self):
        out = ""
        for f, _ in self._fields_:
            if type(getattr(self, f))._type_ == c.c_ubyte:
                out += f"{f} = 0x{bytes(getattr(self, f)).hex()}\n"
            else:
                out += f"{f} = {getattr(self, f).__repr__()}\n"
        return out
    
    def len(self):
        return c.sizeof(self)
    
    def crc8(self):
        barr = bytearray(self)
        barr[type(self.hdr).crc.offset] = 0x00
        crc = 0
        for b in barr:
            for k in range(0, 8):
                crc ^= b
                if crc & 0x80 > 0:
                    crc = (crc << 1) & 0xff
                    crc ^=  0x07
                else:
                    crc = (crc << 1) & 0xff
        return crc

        

class hctrl_hdr(hctrl_pkt_meta):
    _fields_ = [
        ('pre',   c.c_uint8),
        ('id',    c.c_uint8),
        ('type',  hctrl_type),
        ('crc',   c.c_uint8)
    ]

class homectrl_pkt_swstat(hctrl_pkt_meta):
    _fields_ = [
        ('hdr', hctrl_hdr),
        ('sw_stat', c.c_uint8*4),
    ]

class homectrl_pkt_temp(hctrl_pkt_meta):
    _fields_ = [
        ('hdr', hctrl_hdr),
        ('len', c.c_uint8),
        ('temp_data', c.c_uint16*8),
    ]

class homectrl_pkt_temp_hum(hctrl_pkt_meta):
    _fields_ = [
        ('hdr', hctrl_hdr),
        ('hum', c.c_uint16),
        ('pres', c.c_uint16),
        ('temp', c.c_uint16),
    ]

class homectrl_pkt_relais_stat(hctrl_pkt_meta):
    _fields_ = [
        ('hdr', hctrl_hdr),
        ('ser', c.c_uint8),
        ('relais_stat', c.c_uint8*4),
        ('dim_stat', c.c_uint8*4),
    ]

class homectrl_pkt_devinfo(hctrl_pkt_meta):
    _fields_ = [
        ('hdr', hctrl_hdr),
        ('ver_major', c.c_uint8),
        ('ver_minor', c.c_uint8),
        ('mode', c.c_uint8),
        ('uptime_s', c.c_uint8),
        ('uptime_m', c.c_uint8),
        ('uptime_h', c.c_uint16),
    ]




class hctrl_protocol:
    def __init__(self):
        pass
        return

