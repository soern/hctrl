"""
Serial reader protocol handler for async serial communication.
"""
import asyncio
import sys
import time
from typing import Optional
from .hctrl_protocol import HctrlProtocol
from .mqtt_handler import MqttHandler


class SerialReader(asyncio.Protocol):
    """Protocol handler for async serial communication"""
    
    def __init__(self, protocol: HctrlProtocol, mqtt: MqttHandler, port_name: str):
        self.protocol = protocol
        self.mqtt = mqtt
        self.port_name = port_name
        self.transport = None
        self.buffer = bytearray()
        # CRC statistics per port
        self.crc_correct = 0
        self.crc_incorrect = 0
        # Track last time we received a packet for watchdog purposes
        self.last_packet_time = time.monotonic()
    
    def connection_made(self, transport):
        """Called when serial connection is established"""
        # Guard against being called twice (shouldn't happen, but serial_asyncio might have bugs)
        if self.transport is not None:
            print(f"Warning: connection_made called twice for {self.port_name}, ignoring second call", file=sys.stderr)
            return
        self.transport = transport
        print(f"Serial connection established: {self.port_name}")
        self.last_packet_time = time.monotonic()
    
    def data_received(self, data: bytes):
        """Called when data is received from serial port"""
        # Feed new data to protocol handler - it maintains its own buffer
        # parse_packet adds data to buffer and may return a packet if one is complete
        result = self.protocol.parse_packet(data)
        # Update watchdog timestamp
        self.last_packet_time = time.monotonic()
        
        # Keep trying to extract complete packets from the buffer
        # After adding new data, there might be multiple complete packets buffered.
        # Calling parse_packet with empty bytes skips adding data and only tries
        # to parse from what's already in the buffer.
        while result is not None:
            packet_bytes, _, crc_ok = result
            
            # Track CRC statistics
            if crc_ok:
                self.crc_correct += 1
                # Handle the packet (fire and forget) - pass port_name for statistics
                asyncio.create_task(self.mqtt.handle_packet(packet_bytes, self.port_name, crc_ok=True))
            else:
                self.crc_incorrect += 1
                # Don't process packets with invalid CRC
                # Still print verbose if enabled (handled in mqtt_handler)
                asyncio.create_task(self.mqtt.handle_packet(packet_bytes, self.port_name, crc_ok=False))
            
            # Try to extract the next complete packet from buffer (if any)
            result = self.protocol.parse_packet(b'')
    
    def get_crc_stats(self):
        """Get CRC statistics for this port"""
        # Ratio of incorrect vs correct (not vs total)
        if self.crc_correct == 0:
            if self.crc_incorrect == 0:
                return 0.0, 0, 0  # No data
            else:
                # Only incorrect packets, ratio is undefined, return a high value
                return float('inf'), self.crc_correct, self.crc_incorrect
        ratio = self.crc_incorrect / self.crc_correct
        return ratio, self.crc_correct, self.crc_incorrect
    
    def connection_lost(self, exc):
        """Called when serial connection is lost"""
        # Suppress messages during normal shutdown
        # The transport will handle closing the serial port
        self.transport = None


def portname_to_clientname(portname: str) -> str:
    """
    Convert a port name to a client name for MQTT.
    Matches the format used by mdrop C implementation.
    """
    if "/dev/" in portname:
        return f"homeCtrl{portname[5:]}"
    return "homeCtrlX"

