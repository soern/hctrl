"""
Status display module for mdrop2 - shows real-time device status in terminal.
"""
import time
import sys
import shutil
from typing import Dict, Optional, Tuple, List
from collections import OrderedDict
from .protocol_ctypes import HomectrlHdr, HomectrlPktSwstat, HomectrlPktTemp, HomectrlTypeE
from ctypes import sizeof


class DeviceStatus:
    """Status information for a single device"""
    def __init__(self, device_id: int):
        self.device_id = device_id
        self.sw_serial = 0
        self.sw_group = 0
        self.sw_id = 0
        self.sw_state = "release"
        self.last_swstat_time = 0.0
        self.temp_data = {}  # sensor_index -> (value, timestamp)
        self.last_temp_time = 0.0
        self.line_number = None  # Line number in terminal (None if not displayed)
    
    def update_swstat(self, serial: int, group: int, sw_id: int, state: str):
        """Update switch status"""
        self.sw_serial = serial
        self.sw_group = group
        self.sw_id = sw_id
        self.sw_state = state
        self.last_swstat_time = time.time()
    
    def update_temp(self, sensor_index: int, value: float):
        """Update temperature reading"""
        self.temp_data[sensor_index] = (value, time.time())
        self.last_temp_time = time.time()


class StatusDisplay:
    """Manages the status display in the terminal"""
    
    def __init__(self):
        self.devices: Dict[int, DeviceStatus] = {}
        self.swstat_lines: OrderedDict[int, int] = OrderedDict()  # device_id -> line_number
        self.temp_lines: OrderedDict[int, int] = OrderedDict()  # device_id -> line_number
        self.terminal_height = 24  # Default, will be updated
        self.terminal_width = 80
        self.swstat_start_line = 0
        self.temp_start_line = 0
        self.initialized = False
        self.serial_ports: List[str] = []  # List of connected serial ports
        self.serial_readers: List = []  # List of SerialReader instances for statistics
    
    def _get_terminal_size(self):
        """Get current terminal size"""
        try:
            size = shutil.get_terminal_size()
            self.terminal_height = size.lines
            self.terminal_width = size.columns
        except Exception:
            # Fallback if terminal size can't be determined
            self.terminal_height = 24
            self.terminal_width = 80
    
    def _init_display(self):
        """Initialize the display"""
        if self.initialized:
            return
        
        self._get_terminal_size()
        # Reserve bottom 4 lines for temperature
        self.temp_start_line = max(0, self.terminal_height - 4)
        self.swstat_start_line = 0
        
        # Clear screen and hide cursor
        sys.stdout.write("\033[2J")  # Clear screen
        sys.stdout.write("\033[?25l")  # Hide cursor
        sys.stdout.flush()
        self.initialized = True
    
    def set_serial_ports(self, ports: List[str], serial_readers: List = None):
        """Set the list of connected serial ports and reader instances for statistics"""
        self.serial_ports = ports
        self.serial_readers = serial_readers if serial_readers else []
        self._update_serial_status()
    
    def _move_cursor(self, line: int, col: int = 0):
        """Move cursor to specified line and column (1-based)"""
        sys.stdout.write(f"\033[{line + 1};{col + 1}H")
    
    def _clear_line(self, line: int):
        """Clear a specific line"""
        self._move_cursor(line, 0)
        sys.stdout.write("\033[K")  # Clear to end of line
    
    def _format_swstat_line(self, device: DeviceStatus, age: float) -> str:
        """Format a switch status line"""
        age_str = f"{age:.1f}s" if age > 0 else "now"
        color_code = ""
        reset_code = "\033[0m"
        
        if age > 10.0:
            color_code = "\033[90m"  # Grey
            reset_code = "\033[0m"
        
        return f"{color_code}ID {device.device_id:02x}: sw/{device.sw_group}/{device.sw_id} = {device.sw_state:7s} (serial: {device.sw_serial:02x}, age: {age_str}){reset_code}"
    
    def _format_temp_line(self, device: DeviceStatus, age: float) -> str:
        """Format a temperature status line"""
        if not device.temp_data:
            return f"ID {device.device_id:02x}: no temp data"
        
        color_code = ""
        reset_code = "\033[0m"
        
        if age > 90.0:
            color_code = "\033[90m"  # Grey
            reset_code = "\033[0m"
        
        temp_strs = []
        for sensor_idx in sorted(device.temp_data.keys()):
            value, _ = device.temp_data[sensor_idx]
            temp_strs.append(f"s{sensor_idx}:{value:.1f}°C")
        
        temp_str = ", ".join(temp_strs)
        age_str = f"{age:.1f}s" if age > 0 else "now"
        
        return f"{color_code}ID {device.device_id:02x}: {temp_str} (age: {age_str}){reset_code}"
    
    def _allocate_swstat_line(self, device_id: int) -> int:
        """Allocate a line for switch status, removing oldest if needed"""
        if device_id in self.swstat_lines:
            return self.swstat_lines[device_id]
        
        # Check if we have space (reserve bottom 4 lines for temperature)
        max_swstat_lines = max(0, self.temp_start_line)
        
        if len(self.swstat_lines) < max_swstat_lines:
            # We have space, assign next available line
            line = len(self.swstat_lines)
            self.swstat_lines[device_id] = line
            return line
        else:
            # No space, remove oldest
            if len(self.swstat_lines) > 0:
                oldest_id, oldest_line = next(iter(self.swstat_lines.items()))
                del self.swstat_lines[oldest_id]
                if oldest_id in self.devices:
                    self.devices[oldest_id].line_number = None
                
                # Reuse the line
                self.swstat_lines[device_id] = oldest_line
                return oldest_line
            else:
                # Fallback if no lines available
                return 0
    
    def _allocate_temp_line(self, device_id: int) -> int:
        """Allocate a line for temperature, removing oldest if needed"""
        if device_id in self.temp_lines:
            return self.temp_lines[device_id]
        
        # We have max 4 lines for temperature
        max_temp_lines = 4
        
        if len(self.temp_lines) < max_temp_lines:
            # We have space, assign next available line
            line = self.temp_start_line + len(self.temp_lines)
            self.temp_lines[device_id] = line
            return line
        else:
            # No space, remove oldest
            oldest_id, oldest_line = next(iter(self.temp_lines.items()))
            del self.temp_lines[oldest_id]
            
            # Reuse the line
            self.temp_lines[device_id] = oldest_line
            return oldest_line
    
    def update_swstat(self, device_id: int, serial: int, group: int, sw_id: int, state: str):
        """Update and display switch status"""
        self._init_display()
        
        if device_id not in self.devices:
            self.devices[device_id] = DeviceStatus(device_id)
        
        device = self.devices[device_id]
        old_serial = device.sw_serial
        
        device.update_swstat(serial, group, sw_id, state)
        
        # If serial changed, refresh the line
        if old_serial != serial or device_id not in self.swstat_lines:
            line = self._allocate_swstat_line(device_id)
            device.line_number = line
            
            self._clear_line(line)
            age = time.time() - device.last_swstat_time
            line_text = self._format_swstat_line(device, age)
            self._move_cursor(line, 0)
            sys.stdout.write(line_text)
            sys.stdout.flush()
        else:
            # Just update the existing line
            line = self.swstat_lines[device_id]
            age = time.time() - device.last_swstat_time
            line_text = self._format_swstat_line(device, age)
            self._clear_line(line)
            self._move_cursor(line, 0)
            sys.stdout.write(line_text)
            sys.stdout.flush()
    
    def update_temp(self, device_id: int, sensor_index: int, value: float):
        """Update and display temperature"""
        self._init_display()
        
        if device_id not in self.devices:
            self.devices[device_id] = DeviceStatus(device_id)
        
        device = self.devices[device_id]
        device.update_temp(sensor_index, value)
        
        # Allocate/update temperature line
        line = self._allocate_temp_line(device_id)
        
        self._clear_line(line)
        age = time.time() - device.last_temp_time
        line_text = self._format_temp_line(device, age)
        self._move_cursor(line, 0)
        sys.stdout.write(line_text)
        sys.stdout.flush()
    
    def _update_serial_status(self):
        """Update serial port status in bottom right corner with CRC statistics"""
        if not self.initialized or not self.serial_ports:
            return
        
        # Build port statistics
        port_stats = []
        for i, port in enumerate(self.serial_ports):
            port_short = port.split('/')[-1]  # Just show ttyUSB0, etc.
            
            # Get CRC statistics if reader is available
            if i < len(self.serial_readers) and hasattr(self.serial_readers[i], 'get_crc_stats'):
                ratio, correct, incorrect = self.serial_readers[i].get_crc_stats()
                if correct + incorrect > 0:
                    if ratio == float('inf'):
                        port_stats.append(f"{port_short}: inf err (0/{incorrect})")
                    else:
                        ratio_pct = ratio * 100.0
                        port_stats.append(f"{port_short}: {ratio_pct:.1f}% err ({correct}/{incorrect})")
                else:
                    port_stats.append(f"{port_short}: no data")
            else:
                port_stats.append(port_short)
        
        # Format serial port status
        port_str = ", ".join(port_stats)
        status_text = f"Ports: {port_str}"
        
        # Position in bottom right corner (use last 2 lines: stats on second-to-last, ports on last)
        stats_line = self.terminal_height - 2  # Second to last line
        ports_line = self.terminal_height - 1  # Last line
        
        # Clear and write statistics line
        self._move_cursor(stats_line, 0)
        sys.stdout.write("\033[K")  # Clear line
        
        # Write port status on last line
        col = max(0, self.terminal_width - len(status_text) - 1)
        self._move_cursor(ports_line, col)
        sys.stdout.write(status_text)
        sys.stdout.flush()
    
    def refresh_all(self):
        """Refresh all displayed lines with current age information"""
        if not self.initialized:
            return
        
        current_time = time.time()
        
        # Refresh switch status lines
        for device_id, line in self.swstat_lines.items():
            if device_id in self.devices:
                device = self.devices[device_id]
                age = current_time - device.last_swstat_time
                line_text = self._format_swstat_line(device, age)
                self._clear_line(line)
                self._move_cursor(line, 0)
                sys.stdout.write(line_text)
        
        # Refresh temperature lines - only show devices that actually have temperature data
        temp_lines_to_remove = []
        for device_id, line in self.temp_lines.items():
            if device_id in self.devices:
                device = self.devices[device_id]
                # Only display if device has temperature data
                if device.temp_data:
                    age = current_time - device.last_temp_time
                    line_text = self._format_temp_line(device, age)
                    self._clear_line(line)
                    self._move_cursor(line, 0)
                    sys.stdout.write(line_text)
                else:
                    # Device has no temperature data, clear the line and mark for removal
                    self._clear_line(line)
                    temp_lines_to_remove.append(device_id)
            else:
                # Device no longer exists, mark for removal
                temp_lines_to_remove.append(device_id)
        
        # Remove temperature lines for devices without temperature data
        for device_id in temp_lines_to_remove:
            if device_id in self.temp_lines:
                del self.temp_lines[device_id]
        
        # Update serial port status
        self._update_serial_status()
        
        sys.stdout.flush()
    
    def get_status_dict(self) -> dict:
        """Get current status as a dictionary (for JSON serialization)"""
        current_time = time.time()
        devices_data = {}
        
        for device_id, device in self.devices.items():
            sw_age = current_time - device.last_swstat_time if device.last_swstat_time > 0 else 0
            temp_age = current_time - device.last_temp_time if device.last_temp_time > 0 else 0
            
            temp_data = {}
            for sensor_idx, (value, _) in device.temp_data.items():
                temp_data[sensor_idx] = value
            
            devices_data[device_id] = {
                'device_id': device_id,
                'switch': {
                    'serial': device.sw_serial,
                    'group': device.sw_group,
                    'id': device.sw_id,
                    'state': device.sw_state,
                    'age_seconds': sw_age
                },
                'temperature': {
                    'sensors': temp_data,
                    'age_seconds': temp_age
                }
            }
        
        return {
            'devices': devices_data,
            'serial_ports': self.serial_ports,
            'timestamp': current_time
        }
    
    def cleanup(self):
        """Clean up display (show cursor, clear formatting)"""
        if self.initialized:
            sys.stdout.write("\033[?25h")  # Show cursor
            sys.stdout.write("\033[0m")  # Reset formatting
            sys.stdout.flush()
            self.initialized = False

