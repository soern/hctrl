"""
CRC8-CCITT implementation matching the C code in host/common/host_crc8.c
"""
from .protocol_ctypes import HOMECTRL_CRC8_IV


def crc8_ccitt_update(in_crc: int, in_data: int) -> int:
    """
    Update CRC8-CCITT with one byte of data.
    Matches the C implementation in host_crc8.c
    """
    data = in_crc ^ in_data
    
    for i in range(8):
        if (data & 0x80) != 0:
            data = ((data << 1) ^ 0x07) & 0xFF
        else:
            data = (data << 1) & 0xFF
    
    return data


def crc8_packet(packet_data: bytes, packet_len: int) -> int:
    """
    Calculate CRC8 for a packet.
    The CRC field in the packet should be set to 0 when calculating.
    Matches homectrl_crc_packet() in homectrl_common.c
    
    Args:
        packet_data: Packet bytes
        packet_len: Length of packet to calculate CRC for
        
    Returns:
        Calculated CRC8 value
    """
    # CRC position is at offset 3 in the header (homectrl_hdr_t.crc)
    crc_pos = 3
    c = HOMECTRL_CRC8_IV
    
    for i in range(packet_len):
        if i == crc_pos:
            # When calculating CRC, the CRC field itself is treated as 0x00
            c = crc8_ccitt_update(c, 0x00)
        else:
            c = crc8_ccitt_update(c, packet_data[i])
    
    return c

