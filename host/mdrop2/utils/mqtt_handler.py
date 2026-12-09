"""
MQTT handler for forwarding homeautomation protocol messages to MQTT broker.
Matches the format used by mdrop C implementation.
"""
from typing import Dict, Optional
from ctypes import sizeof
from .protocol_ctypes import (
    HomectrlHdr, HomectrlPktSwstat, HomectrlPktTemp, HomectrlPktHpt, HomectrlTypeE,
    HomectrlPktRelaisSet, HomectrlPktRelaisStat, HomectrlPktDevinfo,
    HomectrlPktDbgStr, HA_DBG_TAG_FWVER
)
from .crc8 import crc8_packet
import asyncio
import json
import sys
try:
    from aiomqtt import Client
    AIOMQTT_AVAILABLE = True
except ImportError:
    AIOMQTT_AVAILABLE = False
    # Fallback to paho-mqtt if aiomqtt is not available
    try:
        import paho.mqtt.client as mqtt
        PAHO_MQTT_AVAILABLE = True
    except ImportError:
        PAHO_MQTT_AVAILABLE = False


class SwctrlState:
    """State tracking for switch control"""
    def __init__(self):
        self.sw_group = 0
        self.sw_id = 0
        self.event = 0
        self.serial = 0


class MqttHandler:
    """Handler for MQTT message publishing"""
    
    def __init__(self, broker_host: str = "localhost", broker_port: int = 1883, verbose: bool = False, client_id: str = None, status_display=None, daemon_server=None):
        self.broker_host = broker_host
        self.broker_port = broker_port
        self.client = None
        self.swctrl_states: Dict[int, SwctrlState] = {}
        self.use_aiomqtt = AIOMQTT_AVAILABLE
        self.verbose = verbose
        self.client_id = client_id or "homeCtrlX"
        self.status_display = status_display
        self.daemon_server = daemon_server  # DaemonServer instance for verbose logging
        
    async def connect(self):
        """Connect to MQTT broker"""
        if self.use_aiomqtt:
            self.client = Client(
                hostname=self.broker_host,
                port=self.broker_port,
                client_id=self.client_id
            )
            await self.client.__aenter__()
        elif PAHO_MQTT_AVAILABLE:
            # For paho-mqtt, we'll use a synchronous wrapper
            self.client = mqtt.Client(client_id=self.client_id)
            self.client.connect(self.broker_host, self.broker_port, 60)
            self.client.loop_start()
        else:
            raise RuntimeError("No MQTT library available. Install aiomqtt or paho-mqtt")
    
    async def disconnect(self):
        """Disconnect from MQTT broker"""
        if self.use_aiomqtt and self.client:
            await self.client.__aexit__(None, None, None)
        elif self.client:
            self.client.loop_stop()
            self.client.disconnect()
    
    async def publish(self, topic: str, payload: str, retain: bool = True, timeout: float = 5.0):
        """Publish a message to MQTT with timeout"""
        if self.client is None:
            # Don't print error for every failed publish - just silently fail
            # This prevents log spam when MQTT is disconnected
            return
        
        if self.use_aiomqtt:
            try:
                # aiomqtt publish signature: publish(topic, payload, qos=0, retain=False)
                # Match original mdrop: qos=0, retain=True
                # Add timeout to prevent indefinite blocking
                await asyncio.wait_for(
                    self.client.publish(topic, payload, retain=retain),
                    timeout=timeout
                )
            except asyncio.TimeoutError:
                # MQTT publish timed out - this is a serious issue
                print(f"Error: MQTT publish to {topic} timed out after {timeout}s", file=sys.stderr)
                # Don't raise - allow processing to continue, but log the issue
                return
            except Exception as e:
                # Log error but don't raise - allow processing to continue
                print(f"Error publishing MQTT message to {topic}: {e}", file=sys.stderr)
                return
        else:
            # For paho-mqtt, use synchronous publish (no timeout support, but should be fast)
            try:
                # Match original mdrop: qos=0, retain=True
                result = self.client.publish(topic, payload, qos=0, retain=retain)
                if result.rc != 0:  # MQTT_ERR_SUCCESS = 0
                    print(f"Error publishing MQTT message to {topic}: rc={result.rc}", file=sys.stderr)
            except Exception as e:
                print(f"Error publishing MQTT message to {topic}: {e}", file=sys.stderr)
    
    def _get_type_name(self, pkt_type: HomectrlTypeE) -> str:
        """Get human-readable packet type name"""
        type_names = {
            HomectrlTypeE.ha_type_swstat: "swstat",
            HomectrlTypeE.ha_type_temp: "temp",
            HomectrlTypeE.ha_type_temp_hum: "temp_hum",
            HomectrlTypeE.ha_type_dbg_str: "dbg_str",
            HomectrlTypeE.ha_type_dbg: "dbg",
            HomectrlTypeE.ha_type_dbg_echo_rq: "dbg_echo_rq",
            HomectrlTypeE.ha_type_dbg_echo_reply: "dbg_echo_reply",
            HomectrlTypeE.ha_type_ctrl_rst: "ctrl_rst",
            HomectrlTypeE.ha_type_devinfo: "devinfo",
            HomectrlTypeE.ha_bl485_init: "bl485_init",
            HomectrlTypeE.ha_bl485_boot: "bl485_boot",
            HomectrlTypeE.ha_bl485_error: "bl485_error",
            HomectrlTypeE.ha_bl485_fill_page: "bl485_fill_page",
            HomectrlTypeE.ha_bl485_crc_page: "bl485_crc_page",
            HomectrlTypeE.ha_bl485_commit_page: "bl485_commit_page",
        }
        return type_names.get(pkt_type, f"unknown_{pkt_type.value:02x}")
    
    def _get_serial_number(self, packet_bytes: bytes, pkt_type: HomectrlTypeE) -> Optional[int]:
        """Extract serial number from packet if it has one"""
        if pkt_type == HomectrlTypeE.ha_type_swstat:
            if len(packet_bytes) >= sizeof(HomectrlPktSwstat):
                pkt = HomectrlPktSwstat.from_buffer_copy(packet_bytes[:sizeof(HomectrlPktSwstat)])
                return pkt.ser
        # Check for relais packets (they also have serial numbers)
        # Note: relais packet types are not in the enum yet, but if they were:
        # if pkt_type == HomectrlTypeE.ha_type_relaisset:
        #     if len(packet_bytes) >= sizeof(HomectrlPktRelaisSet):
        #         pkt = HomectrlPktRelaisSet.from_buffer_copy(packet_bytes[:sizeof(HomectrlPktRelaisSet)])
        #         return pkt.ser
        # Similar for HomectrlPktRelaisStat
        return None
    
    def _verify_crc(self, packet_bytes: bytes) -> bool:
        """Verify CRC of a packet"""
        if len(packet_bytes) < sizeof(HomectrlHdr):
            return False
        calculated_crc = crc8_packet(packet_bytes, len(packet_bytes))
        hdr = HomectrlHdr.from_buffer_copy(packet_bytes[:sizeof(HomectrlHdr)])
        return hdr.crc == calculated_crc
    
    def _print_verbose_packet(self, packet_bytes: bytes, pkt_type: HomectrlTypeE):
        """Print verbose packet information"""
        if not self.verbose:
            return
        
        if len(packet_bytes) < sizeof(HomectrlHdr):
            return
        
        hdr = HomectrlHdr.from_buffer_copy(packet_bytes[:sizeof(HomectrlHdr)])
        type_name = self._get_type_name(pkt_type)
        serial = self._get_serial_number(packet_bytes, pkt_type)
        
        # Get remaining data (everything after header)
        remaining_data = packet_bytes[sizeof(HomectrlHdr):]
        data_hex = remaining_data.hex() if len(remaining_data) > 0 else ""
        
        # Verify CRC
        crc_ok = self._verify_crc(packet_bytes)
        
        # Build output string
        output = f"{type_name} src: {hdr.id:02x}"
        if serial is not None:
            output += f", serial: {serial:02x}"
        if data_hex:
            output += f", data: {data_hex}"
        
        # Add CRC status with color codes
        if crc_ok:
            output += f" [\033[32m ok \033[39m]"  # Green
        else:
            output += f" [\033[31mFAIL\033[39m]"  # Red
        
        # Print to console if not in daemon mode or if verbose is enabled
        if self.verbose:
            print(output)
        
        # Also send to daemon server if available (for daemon mode)
        if self.daemon_server:
            self.daemon_server.add_verbose_message(output)
    
    async def handle_swstat(self, pkt: HomectrlPktSwstat):
        """
        Handle switch status packet and publish to MQTT.
        Matches mqtt_swctrl_tx() from mdrop/main.c
        """
        sw_idx = 0
        sw_group = 0
        sw_id = 0
        event = 255
        serial = pkt.ser
        
        # Initialize state if needed
        if pkt.hdr.id not in self.swctrl_states:
            self.swctrl_states[pkt.hdr.id] = SwctrlState()
        
        ls = self.swctrl_states[pkt.hdr.id]
        
        # Check if all switches are released (0xff)
        all_released = True
        first_non_ff_idx = 0
        for i in range(len(pkt.sw_stat)):
            if pkt.sw_stat[i] != 0xff:
                all_released = False
                first_non_ff_idx = i
                break
        
        if all_released:
            # All switches released - use last known switch position
            mqtt_state = "release"
            sw_group = ls.sw_group
            sw_id = ls.sw_id
            event = 0
        else:
            # Switch pressed - find which switch
            sw_msk = pkt.sw_stat[first_non_ff_idx] & 0x0F
            sw_idx = first_non_ff_idx * 2
            
            if (pkt.sw_stat[first_non_ff_idx] & 0xF0) != 0xF0:
                sw_idx += 1
                sw_msk = pkt.sw_stat[first_non_ff_idx] >> 4
            
            sw_group = sw_idx
            sw_msk &= 0x0F
            sw_msk ^= 0x0F  # Invert mask
            
            # Determine switch ID from mask
            if sw_msk == 0x01:
                sw_id = 0
            elif sw_msk == 0x02:
                sw_id = 1
            elif sw_msk == 0x04:
                sw_id = 2
            elif sw_msk == 0x08:
                sw_id = 3
            else:
                # Invalid mask - this shouldn't happen for a valid press
                # Don't send a press event with invalid sw_id
                print(f"Invalid sw_msk: {sw_msk:02x} -- stat = {pkt.sw_stat[first_non_ff_idx]:02x}, ignoring")
                return  # Don't process invalid switch events
            
            mqtt_state = "press"
            event = 1
        
        # Only transmit on change (check serial number)
        if ls.serial != serial:
            topic = f"rs485/{pkt.hdr.id:02x}/sw/{sw_group}/{sw_id}"
            await self.publish(topic, mqtt_state)
            if not self.status_display:  # Only print if not in status mode
                print(f"Sending MQTT msg: {topic} = {mqtt_state}")
        
        # Update status display if enabled
        if self.status_display:
            self.status_display.update_swstat(pkt.hdr.id, serial, sw_group, sw_id, mqtt_state)
        
        # Update state
        ls.sw_id = sw_id
        ls.sw_group = sw_group
        ls.event = event
        ls.serial = serial
    
    async def handle_temp(self, pkt: HomectrlPktTemp):
        """
        Handle temperature packet and publish to MQTT.
        Matches mqtt_treport_tx() from mdrop/main.c
        """
        # Validate len field - should be 1-8 (max 8 sensors)
        # If len is 0 but there's data, assume all 1 sensor (firmware bug workaround)
        sensor_count = pkt.len
        if sensor_count == 0:
            # Check if there's actual data in the packet
            has_data = any(pkt.data[i] != 0 for i in range(8))
            if has_data:
                sensor_count = 1
            else:
                # No data, nothing to process
                return
        elif sensor_count > 8:
            print(f"Warning: Temperature packet from {pkt.hdr.id:02x} has invalid len={sensor_count}, clamping to 8", file=sys.stderr)
            sensor_count = 8
        
        for i in range(sensor_count):
            temp_value = pkt.data[i] * 0.1
            topic = f"rs485/{pkt.hdr.id:02x}/temperature/{i}"
            payload = f"{temp_value:.4f}"
            await self.publish(topic, payload)
            
            # Update status display if enabled
            if self.status_display:
                self.status_display.update_temp(pkt.hdr.id, i, temp_value)
            else:
                print(f"Temperature report id = {pkt.hdr.id:02x}, #{i} ({pkt.data[i]:04x}) {temp_value:.4f}")

    async def handle_temp_hum(self, pkt: HomectrlPktHpt):
        """
        Handle temp_hum packet (0xa6, BME280) and publish to MQTT.

        Firmware units (firmware/lib/bme280/bme280.c:266-270):
          temp = 1/16 degC, hum = 0.1 %RH, pres = 0.1 hPa
        One sensor set per packet, unlike the 0xa5 path.
        """
        temp_value = pkt.temp / 16.0
        hum_value = pkt.hum / 10.0
        pres_value = pkt.pres / 10.0

        dev = pkt.hdr.id
        await self.publish(f"rs485/{dev:02x}/temperature/0", f"{temp_value:.4f}")
        await self.publish(f"rs485/{dev:02x}/humidity/0", f"{hum_value:.4f}")
        await self.publish(f"rs485/{dev:02x}/pressure/0", f"{pres_value:.4f}")

        # status display only knows about temperature; feed it the temp part
        if self.status_display:
            self.status_display.update_temp(dev, 0, temp_value)
        else:
            print(f"Temp/hum/press report id = {dev:02x}, "
                  f"{temp_value:.4f} C, {hum_value:.4f} %, {pres_value:.4f} hPa")
    
    async def handle_fwver(self, packet_bytes: bytes):
        """FWVER report (dbg tag 0xFE): [len, tag, major, minor, hash[4] LE].

        hash = git rev-parse --short=8 as LE uint32; low nibble 0xC marks a
        dirty tree (rendered '+'); 0xFFFFFFFF = unknown."""
        off = sizeof(HomectrlHdr) + 1  # skip len byte
        major = packet_bytes[off + 1]
        minor = packet_bytes[off + 2]
        h = int.from_bytes(packet_bytes[off + 3:off + 7], "little")
        if h == 0xFFFFFFFF:
            git = "unknown"
        else:
            git = "%08x" % h
            if h & 0xF == 0xC:
                git = git[:-1] + "+"
        payload = json.dumps({"major": major, "minor": minor, "git": git})
        topic = f"rs485/{packet_bytes[1]:02x}/fwver"
        await self.publish(topic, payload)
        print(f"Firmware version: src {packet_bytes[1]:02x}, {major}.{minor}, git {git}")

    async def handle_packet(self, packet_bytes: bytes, port_name: str = None, crc_ok: bool = True):
        """
        Handle a parsed packet and forward to MQTT if applicable.
        
        Args:
            packet_bytes: The packet data
            port_name: Name of the serial port this packet came from (for statistics)
            crc_ok: Whether CRC is valid (if False, packet won't be processed)
        """
        if len(packet_bytes) < sizeof(HomectrlHdr):
            return
        
        # Verify CRC FIRST - if invalid, we can't trust any data in the packet
        if crc_ok is None:
            crc_ok = self._verify_crc(packet_bytes)
        
        if not crc_ok:
            # For invalid CRC, we can't trust the device ID or any other data
            # Only print verbose if enabled (without trying to parse device ID)
            if self.verbose:
                # Try to parse header for verbose output, but don't trust it
                try:
                    hdr = HomectrlHdr.from_buffer_copy(packet_bytes[:sizeof(HomectrlHdr)])
                    remaining_data = packet_bytes[sizeof(HomectrlHdr):]
                    data_hex = remaining_data.hex() if len(remaining_data) > 0 else ""
                    output = f"invalid_crc src: {hdr.id:02x}, data: {data_hex} [\033[31mFAIL\033[39m]"
                    print(output)
                    if self.daemon_server:
                        self.daemon_server.add_verbose_message(output)
                except Exception:
                    # If we can't even parse the header, just show raw data
                    output = f"invalid_crc data: {packet_bytes.hex()} [\033[31mFAIL\033[39m]"
                    print(output)
                    if self.daemon_server:
                        self.daemon_server.add_verbose_message(output)
            # Don't forward packets with invalid CRC - don't update status display either
            return
        
        # CRC is valid, now we can safely parse the header
        hdr = HomectrlHdr.from_buffer_copy(packet_bytes[:sizeof(HomectrlHdr)])
        
        try:
            pkt_type = HomectrlTypeE(hdr.type)
        except ValueError:
            if self.verbose:
                print(f"unknown_{hdr.type:02x} src: {hdr.id:02x}, data: {packet_bytes[sizeof(HomectrlHdr):].hex()} [\033[31mFAIL\033[39m]")
            else:
                print(f"Unknown packet type: {hdr.type:02x}")
            return
        
        # Print verbose packet information if enabled
        self._print_verbose_packet(packet_bytes, pkt_type)
        
        if pkt_type == HomectrlTypeE.ha_type_swstat:
            if len(packet_bytes) >= sizeof(HomectrlPktSwstat):
                pkt = HomectrlPktSwstat.from_buffer_copy(packet_bytes[:sizeof(HomectrlPktSwstat)])
                await self.handle_swstat(pkt)
        
        elif pkt_type == HomectrlTypeE.ha_type_temp:
            if len(packet_bytes) >= sizeof(HomectrlPktTemp):
                pkt = HomectrlPktTemp.from_buffer_copy(packet_bytes[:sizeof(HomectrlPktTemp)])
                await self.handle_temp(pkt)
        
        elif pkt_type == HomectrlTypeE.ha_type_temp_hum:
            if len(packet_bytes) >= sizeof(HomectrlPktHpt):
                pkt = HomectrlPktHpt.from_buffer_copy(packet_bytes[:sizeof(HomectrlPktHpt)])
                await self.handle_temp_hum(pkt)

        elif pkt_type == HomectrlTypeE.ha_type_devinfo:
            if len(packet_bytes) >= sizeof(HomectrlPktDevinfo):
                pkt = HomectrlPktDevinfo.from_buffer_copy(packet_bytes[:sizeof(HomectrlPktDevinfo)])
                mode_str = "bootloader" if pkt.mode == 1 else "normal"
                print(f"Device info: src {pkt.hdr.id:02x}, mode {mode_str}, "
                      f"version {pkt.ver_major}.{pkt.ver_minor}, "
                      f"uptime {pkt.uptime_h}hr {pkt.uptime_m}m {pkt.uptime_s}s, "
                      f"CRC: {pkt.hdr.crc:02x}")
        
        elif pkt_type in (HomectrlTypeE.ha_type_dbg, HomectrlTypeE.ha_type_dbg_str):
            if len(packet_bytes) >= sizeof(HomectrlHdr) + 1:
                pkt_len = packet_bytes[sizeof(HomectrlHdr)]
                if len(packet_bytes) >= sizeof(HomectrlHdr) + 1 + pkt_len:
                    if pkt_type == HomectrlTypeE.ha_type_dbg_str:
                        dbg_str = packet_bytes[sizeof(HomectrlHdr)+1:sizeof(HomectrlHdr)+1+pkt_len].decode('utf-8', errors='ignore')
                        print(f"Debug message: '{dbg_str}'")
                    elif pkt_len >= 7 and packet_bytes[sizeof(HomectrlHdr)+1] == HA_DBG_TAG_FWVER:
                        # FWVER report: [len, tag, major, minor, hash[4] LE]
                        await self.handle_fwver(packet_bytes)
                    else:
                        print(f"Debug data: {packet_bytes[sizeof(HomectrlHdr)+1:sizeof(HomectrlHdr)+1+pkt_len].hex()}")

