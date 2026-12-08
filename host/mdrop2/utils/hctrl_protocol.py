"""
HomeCtrl protocol handler class for parsing and handling packets.
"""
from typing import Optional, Tuple
from ctypes import sizeof
from .protocol_ctypes import (
    HomectrlHdr, HomectrlPktSwstat, HomectrlPktTemp, HomectrlPktHpt,
    HomectrlPktDbgEcho, HomectrlPktCtrlRst, HomectrlPktDevinfo,
    HomectrlTypeE, HOMECTRL_PREAMBLE, HOMECTRL_RX_BUF_SIZE,
    Bl485FillPage, Bl485Error, Bl485CrcPage
)
from .crc8 import crc8_packet


class HctrlProtocol:
    """Handler for homeautomation protocol packets"""
    
    def __init__(self):
        self.rxbuf = bytearray()
        self.rxbuf_len = 0
        self.expect_len = 0
        self.my_addr = 0x00  # On host, we accept all addresses
    
    def reset_rxbuf(self):
        """Reset the receive buffer"""
        self.rxbuf = bytearray(HOMECTRL_RX_BUF_SIZE)  # Initializes to zeros
        self.rxbuf_len = 0
    
    def align_rxbuf(self):
        """
        Attempt to recover from a garbled buffer by finding the next preamble.
        """
        pre_found = False
        pre_offset = 0
        
        # Search for preamble starting from position 1
        for pre_offset in range(1, self.rxbuf_len):
            if self.rxbuf[pre_offset] == HOMECTRL_PREAMBLE:
                pre_found = True
                break
        
        if pre_found:
            # Move buffer to start of preamble
            self.rxbuf_len -= pre_offset
            self.rxbuf[:self.rxbuf_len] = self.rxbuf[pre_offset:pre_offset + self.rxbuf_len]
            
            if self.rxbuf_len < sizeof(HomectrlHdr):
                return  # Not enough data yet
        else:
            # No preamble found, clear buffer
            self.reset_rxbuf()
    
    def pktlen(self, pkt_type: int, buf: bytes) -> int:
        """
        Get the expected packet length for a given packet type.
        Matches homectrl_pktlen() in homectrl_common.c
        """
        if len(buf) < sizeof(HomectrlHdr):
            return 0
        
        hdr = HomectrlHdr.from_buffer_copy(buf[:sizeof(HomectrlHdr)])
        
        try:
            pkt_type_enum = HomectrlTypeE(pkt_type)
        except ValueError:
            return 0
        
        if pkt_type_enum == HomectrlTypeE.ha_type_dbg:
            # Variable length packet - will be handled in parse_packet
            return 0
        
        if pkt_type_enum == HomectrlTypeE.ha_type_dbg_str:
            # Variable length packet - will be handled in parse_packet
            return 0
        
        if pkt_type_enum == HomectrlTypeE.ha_type_temp:
            return sizeof(HomectrlPktTemp)

        if pkt_type_enum == HomectrlTypeE.ha_type_temp_hum:
            return sizeof(HomectrlPktHpt)
        
        if pkt_type_enum == HomectrlTypeE.ha_type_swstat:
            return sizeof(HomectrlPktSwstat)
        
        if pkt_type_enum in (HomectrlTypeE.ha_type_dbg_echo_reply, 
                            HomectrlTypeE.ha_type_dbg_echo_rq):
            return sizeof(HomectrlPktDbgEcho)
        
        if pkt_type_enum == HomectrlTypeE.ha_type_ctrl_rst:
            return sizeof(HomectrlPktCtrlRst)
        
        if pkt_type_enum == HomectrlTypeE.ha_type_devinfo:
            return sizeof(HomectrlPktDevinfo)
        
        # Bootloader packets
        if pkt_type_enum == HomectrlTypeE.ha_bl485_fill_page:
            return sizeof(Bl485FillPage)
        
        if pkt_type_enum == HomectrlTypeE.ha_bl485_error:
            return sizeof(Bl485Error)
        
        if pkt_type_enum == HomectrlTypeE.ha_bl485_crc_page:
            return sizeof(Bl485CrcPage)
        
        if pkt_type_enum in (HomectrlTypeE.ha_bl485_init,
                            HomectrlTypeE.ha_bl485_commit_page,
                            HomectrlTypeE.ha_bl485_boot):
            return sizeof(HomectrlHdr)
        
        return 0
    
    def parse_packet(self, data: bytes) -> Optional[Tuple[bytes, int, bool]]:
        """
        Parse a packet from incoming data.
        
        Args:
            data: Raw bytes to parse (can be empty to check buffer for complete packets)
            
        Returns:
            Tuple of (packet_bytes, packet_length, crc_ok) if a packet is found,
            where crc_ok indicates if CRC is valid.
            None if more data is needed or error occurred.
        """
        # Add new data to buffer (if any)
        if len(data) > 0:
            remaining_space = HOMECTRL_RX_BUF_SIZE - self.rxbuf_len
            if remaining_space <= 0:
                # Buffer full, try to align
                self.align_rxbuf()
                remaining_space = HOMECTRL_RX_BUF_SIZE - self.rxbuf_len
            
            add_len = min(len(data), remaining_space)
            self.rxbuf[self.rxbuf_len:self.rxbuf_len + add_len] = data[:add_len]
            self.rxbuf_len += add_len
        
        # Check if we have at least a header
        if self.rxbuf_len < sizeof(HomectrlHdr):
            return None
        
        # Check preamble
        if self.rxbuf[0] != HOMECTRL_PREAMBLE:
            # Try to align buffer
            self.align_rxbuf()
            return None
        
        # Parse header
        hdr = HomectrlHdr.from_buffer_copy(self.rxbuf[:sizeof(HomectrlHdr)])
        
        # Determine expected packet length
        if self.expect_len == 0:
            # Check if this packet is for us (on host, we accept all)
            # For variable length packets, we need to read more
            self.expect_len = self.pktlen(hdr.type, bytes(self.rxbuf[:self.rxbuf_len]))
            
            # Handle variable length packets
            if self.expect_len == 0:
                # Try to determine length from packet type
                if hdr.type in (HomectrlTypeE.ha_type_dbg, HomectrlTypeE.ha_type_dbg_str):
                    if self.rxbuf_len < sizeof(HomectrlHdr) + 1:
                        return None  # Need len field
                    pkt_len_field = self.rxbuf[sizeof(HomectrlHdr)]
                    # Header size without data field
                    raw_hdr_size = sizeof(HomectrlHdr) + 1
                    self.expect_len = raw_hdr_size + pkt_len_field
                else:
                    # Unknown packet type
                    self.align_rxbuf()
                    self.expect_len = 0
                    return None
        
        # Check if we have the full packet
        if self.rxbuf_len < self.expect_len:
            return None  # Need more data
        
        # Verify CRC
        packet_bytes = bytes(self.rxbuf[:self.expect_len])
        calculated_crc = crc8_packet(packet_bytes, self.expect_len)
        
        if hdr.crc != calculated_crc:
            # CRC mismatch - return packet with invalid CRC flag so caller can count it
            # Then try to align
            result = (packet_bytes, self.expect_len, False)  # False = invalid CRC
            self.align_rxbuf()
            self.expect_len = 0
            return result
        
        # Valid packet found
        result = (packet_bytes, self.expect_len, True)  # True = valid CRC
        
        # Remove processed bytes from buffer
        remaining = self.rxbuf_len - self.expect_len
        if remaining > 0:
            self.rxbuf[:remaining] = self.rxbuf[self.expect_len:self.rxbuf_len]
        self.rxbuf_len = remaining
        self.expect_len = 0
        
        return result

