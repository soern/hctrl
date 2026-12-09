"""
ctypes structures for homeautomation protocol definitions.
Converted from common/protocol.h
"""
from ctypes import Structure, c_uint8, c_int16, c_uint16, c_char
import enum

# Constants
HOMECTRL_CRC8_IV = 0x00
HOMECTRL_PREAMBLE = 0xAA
HOMECTRL_RX_BUF_SIZE = 130  # sizeof(homectrl_pkt_dbg_str_t)
HOMECTRL_ADDR_BCAST = 0xFF

# dbg payload tags (data[0] inside ha_type_dbg packets), see common/protocol.h
HA_DBG_TAG_FWVER = 0xFE      # fw version report (target -> host)
HA_DBG_TAG_FWVER_RQ = 0xFF   # fw version report request (host -> target)

# Packet types enum
class HomectrlTypeE(enum.IntEnum):
    ha_type_swstat = 0x5a
    ha_type_temp = 0xa5
    ha_type_temp_hum = 0xa6
    ha_type_dbg_str = 0xf6  # debug string
    ha_type_dbg = 0xfc  # debug data
    ha_type_dbg_echo_rq = 0xfe  # echo data request
    ha_type_dbg_echo_reply = 0xfa  # echo data reply
    ha_type_ctrl_rst = 0xc0  # reset device
    ha_type_devinfo = 0xD1  # device info
    # bootloader
    ha_bl485_init = 0xB1  # init bootloader
    ha_bl485_boot = 0xB7  # boot fw
    ha_bl485_error = 0xBE  # error or status return
    ha_bl485_fill_page = 0xBF  # fill page
    ha_bl485_crc_page = 0xBC  # crc16 page buffer
    ha_bl485_commit_page = 0xB0  # write page


class HomectrlHdr(Structure):
    """Common header for all packets (4 bytes)"""
    _fields_ = [
        ("pre", c_uint8),      # preamble (0xAA)
        ("id", c_uint8),       # source id
        ("type", c_uint8),     # packet type (homectrl_type_e)
        ("crc", c_uint8),      # CRC8 checksum
    ]
    _pack_ = 1


class HomectrlPktSwstat(Structure):
    """Switch status packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("ser", c_uint8),      # serial num
        ("sw_stat", c_uint8 * 4),  # switch status
    ]
    _pack_ = 1


class HomectrlPktTemp(Structure):
    """Temperature packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("len", c_uint8),      # number of sensors
        ("data", c_int16 * 8), # sensor data (homectrl_temp_data_t)
    ]
    _pack_ = 1


class HomectrlPktHpt(Structure):
    """Humidity, pressure, temperature packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("hum", c_uint16),     # humidity
        ("pres", c_uint16),    # pressure
        ("temp", c_int16),     # temperature
    ]
    _pack_ = 1


class HomectrlPktRelaisSet(Structure):
    """Relais set command packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("ser", c_uint8),      # serial num
        ("id0", c_uint8, 4),   # IDs of relais to set (bitfield)
        ("id1", c_uint8, 4),
        ("r0_cmd", c_uint8, 1),
        ("r1_cmd", c_uint8, 1),
        ("r0_do_set", c_uint8, 1),
        ("r1_do_set", c_uint8, 1),
    ]
    _pack_ = 1


class HomectrlPktRelaisStat(Structure):
    """Relais status packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("ser", c_uint8),      # serial num
        ("relais_stat", c_uint8 * 4),  # relais status
    ]
    _pack_ = 1


class HomectrlPktDbg(Structure):
    """Debug packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("len", c_uint8),      # payload len
        ("data", c_uint8 * 16),  # payload data
    ]
    _pack_ = 1


class HomectrlPktDbgStr(Structure):
    """Debug string packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("len", c_uint8),      # payload len
        ("data", c_char * 16),  # payload data
    ]
    _pack_ = 1


class HomectrlPktCtrlRst(Structure):
    """Reset control packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("magic", c_uint8),    # reset magic
    ]
    _pack_ = 1


class HomectrlPktDbgEcho(Structure):
    """Debug echo packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("data", c_uint8 * 8),
    ]
    _pack_ = 1


class HomectrlPktDevinfo(Structure):
    """Device info packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("ver_major", c_uint8),
        ("ver_minor", c_uint8),
        ("mode", c_uint8),
        ("uptime_s", c_uint8),
        ("uptime_m", c_uint8),
        ("uptime_h", c_uint16),
    ]
    _pack_ = 1


class Bl485FillPage(Structure):
    """Bootloader fill page packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("page", c_uint16),
        ("offset", c_uint8),
        ("data", c_uint8 * 8),
    ]
    _pack_ = 1


class Bl485Error(Structure):
    """Bootloader error packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("errornum", c_uint8),
    ]
    _pack_ = 1


class Bl485CrcPage(Structure):
    """Bootloader CRC page packet"""
    _fields_ = [
        ("hdr", HomectrlHdr),
        ("crc16", c_uint16),
    ]
    _pack_ = 1

