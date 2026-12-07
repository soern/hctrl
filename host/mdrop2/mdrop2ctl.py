#!/usr/bin/env python3
"""
mdrop2ctl - Control and monitor mdrop2 daemon
"""
import argparse
import asyncio
import json
import sys
import socket
import os
import signal
import time
import shutil
from daemon_utils import read_pidfile, stop_daemon, is_running


async def connect_to_daemon(socket_path: str):
    """Connect to mdrop2 daemon socket"""
    try:
        reader, writer = await asyncio.open_unix_connection(socket_path)
        return reader, writer
    except FileNotFoundError:
        print(f"Error: Socket not found at {socket_path}. Is mdrop2 daemon running?", file=sys.stderr)
        sys.exit(1)
    except Exception as e:
        print(f"Error connecting to daemon: {e}", file=sys.stderr)
        sys.exit(1)


async def send_command(socket_path: str, command: str, status_display_mode: bool = False):
    """Send a command to the daemon and print response"""
    reader, writer = await connect_to_daemon(socket_path)
    
    try:
        # Send command
        writer.write((command + '\n').encode('utf-8'))
        await writer.drain()
        
        # Read response
        while True:
            line = await reader.readline()
            if not line:
                break
            
            try:
                data = json.loads(line.decode('utf-8'))
                msg_type = data.get('type', 'unknown')
                
                if msg_type == 'welcome':
                    # Ignore welcome message
                    continue
                elif msg_type == 'status':
                    if 'data' in data:
                        if status_display_mode:
                            # Will be handled by status_display_loop
                            return data['data']
                        else:
                            print_status(data['data'])
                    else:
                        print(data.get('message', ''))
                elif msg_type == 'verbose_history':
                    print_verbose_history(data.get('messages', []))
                elif msg_type == 'verbose':
                    print(data.get('message', ''))
                elif msg_type == 'verbose_stream':
                    print("Verbose streaming enabled. Press Ctrl+C to stop.")
                    # Continue reading streaming messages
                    while True:
                        line = await reader.readline()
                        if not line:
                            break
                        try:
                            data = json.loads(line.decode('utf-8'))
                            if data.get('type') == 'verbose':
                                print(data.get('message', ''))
                        except json.JSONDecodeError:
                            pass
                elif msg_type == 'help':
                    print(data.get('message', ''))
                elif msg_type == 'error':
                    print(f"Error: {data.get('message', '')}", file=sys.stderr)
                else:
                    print(line.decode('utf-8'), end='')
            except json.JSONDecodeError:
                print(line.decode('utf-8'), end='')
    
    except KeyboardInterrupt:
        pass
    finally:
        writer.close()
        await writer.wait_closed()
    
    return None


async def status_display_loop(socket_path: str):
    """Real-time status display loop similar to mdrop2.py"""
    # Initialize display
    terminal_height = 24
    terminal_width = 80
    try:
        size = shutil.get_terminal_size()
        terminal_height = size.lines
        terminal_width = size.columns
    except Exception:
        pass
    
    # Clear screen and hide cursor
    sys.stdout.write("\033[2J")  # Clear screen
    sys.stdout.write("\033[?25l")  # Hide cursor
    sys.stdout.flush()
    
    swstat_lines = {}  # device_id -> line_number
    temp_lines = {}  # device_id -> line_number
    temp_start_line = max(0, terminal_height - 4)  # Reserve bottom 4 lines for temperature
    
    try:
        while True:
            # Get status from daemon
            reader, writer = await connect_to_daemon(socket_path)
            try:
                writer.write(b"status\n")
                await writer.drain()
                
                status_data = None
                while True:
                    line = await reader.readline()
                    if not line:
                        break
                    try:
                        data = json.loads(line.decode('utf-8'))
                        if data.get('type') == 'status' and 'data' in data:
                            status_data = data['data']
                            break
                    except json.JSONDecodeError:
                        pass
            finally:
                writer.close()
                await writer.wait_closed()
            
            if status_data is None:
                await asyncio.sleep(1.0)
                continue
            
            devices = status_data.get('devices', {})
            serial_ports = status_data.get('serial_ports', [])
            current_time = status_data.get('timestamp', time.time())
            
            # Allocate lines for switch status
            device_ids = sorted((int(k) for k in devices.keys() if k.isdigit()), reverse=False)
            for device_id in device_ids:
                if device_id not in swstat_lines:
                    # Allocate new line
                    line_num = len(swstat_lines)
                    if line_num < temp_start_line:
                        swstat_lines[device_id] = line_num
                    else:
                        # Remove oldest
                        if swstat_lines:
                            oldest_id = next(iter(swstat_lines))
                            del swstat_lines[oldest_id]
                            swstat_lines[device_id] = len(swstat_lines)
            
            # Display switch status
            for device_id, line_num in swstat_lines.items():
                device_id_str = str(device_id)
                if device_id_str not in devices:
                    continue
                
                device_info = devices[device_id_str]
                switch = device_info.get('switch', {})
                sw_age = switch.get('age_seconds', 999)
                
                if sw_age < 999:
                    age_str = f"{sw_age:.1f}s" if sw_age > 0 else "now"
                    color_code = "\033[90m" if sw_age > 10.0 else ""
                    reset_code = "\033[0m"
                    
                    sw_group = switch.get('group', 0)
                    sw_id = switch.get('id', 0)
                    sw_state = switch.get('state', 'unknown')
                    sw_serial = switch.get('serial', 0)
                    
                    line_text = f"{color_code}ID {device_id:02x}: sw/{sw_group}/{sw_id} = {sw_state:7s} (serial: {sw_serial:02x}, age: {age_str}){reset_code}"
                    
                    # Clear and write line
                    sys.stdout.write(f"\033[{line_num + 1};1H")  # Move to line
                    sys.stdout.write("\033[K")  # Clear to end of line
                    sys.stdout.write(line_text)
            
            # Allocate lines for temperature (bottom 4 lines) - only for devices with actual temperature data
            temp_device_ids = sorted((int(k) for k in devices.keys() if k.isdigit()), reverse=False)
            for device_id in temp_device_ids:
                device_id_str = str(device_id)
                if device_id_str not in devices:
                    continue
                
                device_info = devices[device_id_str]
                temp = device_info.get('temperature', {})
                sensors = temp.get('sensors', {})
                
                # Only allocate line if device has temperature data
                if sensors and device_id not in temp_lines:
                    line_num = temp_start_line + len(temp_lines)
                    if line_num < terminal_height:
                        temp_lines[device_id] = line_num
                    else:
                        # Remove oldest
                        if temp_lines:
                            oldest_id = next(iter(temp_lines))
                            del temp_lines[oldest_id]
                            temp_lines[device_id] = temp_start_line + len(temp_lines)
            
            # Display temperature status - only show devices with actual temperature data
            temp_lines_to_remove = []
            for device_id, line_num in temp_lines.items():
                device_id_str = str(device_id)
                if device_id_str not in devices:
                    temp_lines_to_remove.append(device_id)
                    # Clear the line
                    sys.stdout.write(f"\033[{line_num + 1};1H")  # Move to line
                    sys.stdout.write("\033[K")  # Clear to end of line
                    continue
                
                device_info = devices[device_id_str]
                temp = device_info.get('temperature', {})
                sensors = temp.get('sensors', {})
                temp_age = temp.get('age_seconds', 999)
                
                if sensors:
                    sorted_sensors = sorted((int(k), v) for k, v in sensors.items())
                    temp_str = ', '.join([f"s{i}:{v:.1f}°C" for i, v in sorted_sensors])
                    age_str = f"{temp_age:.1f}s" if temp_age > 0 else "now"
                    color_code = "\033[90m" if temp_age > 90.0 else ""
                    reset_code = "\033[0m"
                    
                    line_text = f"{color_code}ID {device_id:02x}: {temp_str} (age: {age_str}){reset_code}"
                    
                    # Clear and write line
                    sys.stdout.write(f"\033[{line_num + 1};1H")  # Move to line
                    sys.stdout.write("\033[K")  # Clear to end of line
                    sys.stdout.write(line_text)
                else:
                    # No temperature data, clear the line and mark for removal
                    sys.stdout.write(f"\033[{line_num + 1};1H")  # Move to line
                    sys.stdout.write("\033[K")  # Clear to end of line
                    temp_lines_to_remove.append(device_id)
            
            # Remove temperature lines for devices without temperature data
            for device_id in temp_lines_to_remove:
                if device_id in temp_lines:
                    del temp_lines[device_id]
            
            # Display serial ports in bottom right (no CRC stats available from daemon socket)
            if serial_ports:
                port_str = ", ".join([port.split('/')[-1] for port in serial_ports])
                status_text = f"Ports: {port_str}"
                line = terminal_height - 1
                col = max(0, terminal_width - len(status_text) - 1)
                sys.stdout.write(f"\033[{line + 1};{col + 1}H")
                sys.stdout.write(status_text)
            
            sys.stdout.flush()
            
            # Wait before next refresh
            await asyncio.sleep(1.0)
    
    except KeyboardInterrupt:
        pass
    finally:
        # Restore cursor and clear formatting
        sys.stdout.write("\033[?25h")  # Show cursor
        sys.stdout.write("\033[0m")  # Reset formatting
        sys.stdout.flush()


def print_status(status_data):
    """Pretty print status data"""
    if status_data is None:
        print("Status display not enabled in daemon")
        return
    
    devices = status_data.get('devices', {})
    serial_ports = status_data.get('serial_ports', [])
    
    print("=== mdrop2 Status ===")
    print(f"Serial ports: {', '.join(serial_ports) if serial_ports else 'none'}")
    print(f"Timestamp: {status_data.get('timestamp', 0):.1f}")
    print()
    
    if not devices:
        print("No devices detected yet.")
        return
    
    print("Devices:")
    # JSON keys are strings, so convert to int for sorting and formatting
    for device_id_str, device_info in sorted(devices.items(), key=lambda x: int(x[0])):
        try:
            device_id = int(device_id_str)
        except (ValueError, TypeError):
            device_id = device_id_str  # Fallback if conversion fails
        
        print(f"  ID {device_id:02x}:")
        
        switch = device_info.get('switch', {})
        if switch.get('age_seconds', 999) < 999:
            print(f"    Switch: group={switch.get('group')}, id={switch.get('id')}, state={switch.get('state')}, age={switch.get('age_seconds', 0):.1f}s")
        else:
            print(f"    Switch: no data")
        
        temp = device_info.get('temperature', {})
        sensors = temp.get('sensors', {})
        if sensors:
            # Convert sensor indices to int for sorting
            sorted_sensors = sorted((int(k), v) for k, v in sensors.items())
            temp_str = ', '.join([f"s{i}:{v:.1f}°C" for i, v in sorted_sensors])
            print(f"    Temperature: {temp_str}, age={temp.get('age_seconds', 0):.1f}s")
        else:
            print(f"    Temperature: no data")


def print_verbose_history(messages):
    """Print verbose message history"""
    if not messages:
        print("No verbose messages in buffer.")
        return
    
    print(f"=== Recent Verbose Messages ({len(messages)} messages) ===")
    for msg in messages:
        timestamp = msg.get('timestamp', 0)
        message = msg.get('message', '')
        print(f"[{timestamp:.1f}] {message}")


def terminate_daemon(pidfile: str = "/var/run/mdrop/mdrop2.pid"):
    """Terminate the mdrop2 daemon"""
    if not is_running(pidfile):
        print(f"Error: mdrop2 daemon is not running (PID file not found or process not running: {pidfile})", file=sys.stderr)
        sys.exit(1)
    
    pid = read_pidfile(pidfile)
    if pid is None:
        print(f"Error: Could not read PID from {pidfile}", file=sys.stderr)
        sys.exit(1)
    
    try:
        # Send SIGTERM
        os.kill(pid, signal.SIGTERM)
        print(f"Sent SIGTERM to mdrop2 daemon (PID {pid})")
        
        # Wait up to 15 seconds for graceful shutdown
        for i in range(30):  # 30 iterations * 0.5 seconds = 15 seconds
            time.sleep(0.5)
            try:
                os.kill(pid, 0)  # Check if process still exists
            except OSError:
                # Process has terminated
                print("mdrop2 daemon terminated successfully")
                return
        
        # If still running after 15 seconds, send SIGKILL
        print("Daemon did not terminate gracefully after 15 seconds, sending SIGKILL...", file=sys.stderr)
        os.kill(pid, signal.SIGKILL)
        time.sleep(0.5)
        print("mdrop2 daemon forcefully terminated")
    except ProcessLookupError:
        print(f"Error: Process {pid} not found", file=sys.stderr)
        sys.exit(1)
    except PermissionError:
        print(f"Error: Permission denied. Try running with sudo.", file=sys.stderr)
        sys.exit(1)
    except Exception as e:
        print(f"Error terminating daemon: {e}", file=sys.stderr)
        sys.exit(1)


def main():
    """Main entry point"""
    parser = argparse.ArgumentParser(
        description="mdrop2ctl - Control and monitor mdrop2 daemon"
    )
    parser.add_argument(
        "--socket",
        default="/var/run/mdrop/mdrop2.sock",
        help="Unix socket path (default: /var/run/mdrop/mdrop2.sock)"
    )
    parser.add_argument(
        "--pid-file",
        default="/var/run/mdrop/mdrop2.pid",
        help="PID file path (default: /var/run/mdrop/mdrop2.pid)"
    )
    parser.add_argument(
        "command",
        nargs="?",
        default="help",
        choices=["status", "status-live", "verbose", "verbose-stream", "terminate", "help"],
        help="Command to send to daemon"
    )
    
    args = parser.parse_args()
    
    # Handle terminate command separately (doesn't need socket)
    if args.command == "terminate":
        terminate_daemon(args.pid_file)
        return
    
    # Map command names
    command_map = {
        "status": "status",
        "status-live": "status",  # Same command, but will use live display
        "verbose": "verbose",
        "verbose-stream": "verbose stream",
        "help": "help"
    }
    
    command = command_map.get(args.command, args.command)
    
    try:
        if args.command == "status-live":
            # Use real-time status display
            asyncio.run(status_display_loop(args.socket))
        else:
            asyncio.run(send_command(args.socket, command))
    except KeyboardInterrupt:
        if args.command == "status-live":
            # Cursor already restored in status_display_loop
            pass
        else:
            print("\nInterrupted by user")
        sys.exit(0)
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()

