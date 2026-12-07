#!/usr/bin/env python3
"""
mdrop2 - Python daemon for forwarding homeautomation protocol messages
from serial interfaces to MQTT broker.

This is a Python reimplementation of mdrop that supports multiple serial
interfaces and asynchronous operation.
"""
import asyncio
import argparse
import sys
import signal
import os
import time
import serial  # For synchronous port verification and port reset
from typing import List
from os import getpid
from utils.mqtt_handler import MqttHandler
from utils.status_display import StatusDisplay
from utils.serial_reader import SerialReader
from utils.serial_manager import setup_serial_reader, acquire_all_serial_ports


async def main_async(
    transports: List,
    port_names: List[str],
    serial_readers: List,
    mqtt_broker: str,
    mqtt_port: int,
    baudrate: int,
    no_data_timeout: float,
    verbose: bool = False,
    status: bool = False,
):
    """Main async function - ports are already acquired before this is called"""
    # Generate MQTT client name using process ID
    client_name = f"mdrop{getpid()}"
    client_name = "homeCtrlttyUSB1337"
    
    # Initialize status display if enabled
    status_display = None
    if status:
        status_display = StatusDisplay()
        status_display.set_serial_ports(port_names, serial_readers)
    
    # Initialize MQTT handler
    mqtt = MqttHandler(broker_host=mqtt_broker, broker_port=mqtt_port, verbose=verbose, client_id=client_name, status_display=status_display)
    
    # Connect to MQTT broker
    try:
        await mqtt.connect()
        print(f"Connected to MQTT broker at {mqtt_broker}:{mqtt_port} (client: {client_name})")
    except Exception as e:
        print(f"Failed to connect to MQTT broker: {e}", file=sys.stderr)
        # Close serial ports before exiting
        for transport in transports:
            try:
                if hasattr(transport, 'close'):
                    transport.close()
            except Exception:
                pass
        return
    
    # Update all SerialReader instances to use the connected MQTT handler
    for reader in serial_readers:
        if hasattr(reader, 'mqtt'):
            reader.mqtt = mqtt
    
    print(f"mdrop2 started. Monitoring {len(transports)} serial port(s).")
    if not status:
        print("Press Ctrl+C to stop.")
    
    # Run main loop with shutdown handling
    await run_main_loop(
        transports,
        port_names,
        serial_readers,
        mqtt,
        status_display,
        status,
        baudrate,
        no_data_timeout,
    )


async def run_main_loop(
    transports: List,
    port_names: List[str],
    serial_readers: List,
    mqtt: MqttHandler,
    status_display,
    status: bool,
    baudrate: int,
    no_data_timeout: float,
):
    """Run the main loop with shutdown event handling and cleanup"""
    # Set up signal handlers for graceful shutdown
    shutdown_event = asyncio.Event()
    
    def signal_handler():
        """Handle shutdown signals"""
        if not status:
            print("\nShutting down...")
        shutdown_event.set()
    
    # Register signal handlers
    if sys.platform != 'win32':
        loop = asyncio.get_running_loop()
        try:
            loop.add_signal_handler(signal.SIGINT, signal_handler)
            loop.add_signal_handler(signal.SIGTERM, signal_handler)
        except (RuntimeError, NotImplementedError):
            pass  # Signal handlers might not work on all platforms
    
    # Status refresh task
    refresh_task = None
    if status:
        async def status_refresh_task():
            """Periodically refresh status display"""
            while not shutdown_event.is_set():
                if status_display:
                    status_display.refresh_all()
                await asyncio.sleep(1.0)  # Refresh every second
        
        refresh_task = asyncio.create_task(status_refresh_task())

    # Watchdog task to monitor packet flow and restart ports on silence
    loop = asyncio.get_running_loop()
    watchdog_tasks = []

    async def port_watchdog(idx: int):
        port_name = port_names[idx]
        while not shutdown_event.is_set():
            try:
                reader = serial_readers[idx] if idx < len(serial_readers) else None
                transport = transports[idx] if idx < len(transports) else None
                if reader is None or transport is None:
                    await asyncio.sleep(1.0)
                    continue
                
                now = time.monotonic()
                elapsed_receive = now - reader.last_packet_time
                elapsed_process = now - reader.last_processed_time
                
                # Debug logging for watchdog checks
                if elapsed_process > 30.0:  # Log if processing is delayed
                    print(
                        f"Debug: {port_name} - receive elapsed: {elapsed_receive:.1f}s, "
                        f"process elapsed: {elapsed_process:.1f}s, pending: {reader.pending_tasks}",
                        file=sys.stderr
                    )
                
                # Check for processing stall: packets received but not processed
                # This indicates MQTT blocking or task queue backup
                if elapsed_receive < no_data_timeout and elapsed_process > no_data_timeout:
                    print(
                        f"Error: Packets received on {port_name} but not processed for {elapsed_process:.1f}s "
                        f"(pending tasks: {reader.pending_tasks}), restarting port",
                        file=sys.stderr,
                    )
                    # Close existing transport
                    try:
                        transport.close()
                    except Exception:
                        pass
                    await asyncio.sleep(0.1)
                    # Attempt to recreate transport/reader
                    new_transport = await setup_serial_reader(loop, port_name, baudrate, mqtt)
                    if new_transport:
                        transports[idx] = new_transport
                        if hasattr(new_transport, "_reader"):
                            new_reader = new_transport._reader
                            serial_readers[idx] = new_reader
                            # Ensure reader uses current MQTT instance
                            if hasattr(new_reader, "mqtt"):
                                new_reader.mqtt = mqtt
                            # Update status display with new reader list
                            if status_display:
                                status_display.set_serial_ports(port_names, serial_readers)
                        # Reset watchdog timers
                        serial_readers[idx].last_packet_time = time.monotonic()
                        serial_readers[idx].last_processed_time = time.monotonic()
                    else:
                        # If restart failed, avoid tight loop
                        await asyncio.sleep(5.0)
                        continue
                # Check for no data received
                elif elapsed_receive > no_data_timeout:
                    print(
                        f"Error: No data received on {port_name} for {elapsed_receive:.1f}s, restarting port",
                        file=sys.stderr,
                    )
                    # Close existing transport
                    try:
                        transport.close()
                    except Exception:
                        pass
                    await asyncio.sleep(0.1)
                    # Attempt to recreate transport/reader
                    new_transport = await setup_serial_reader(loop, port_name, baudrate, mqtt)
                    if new_transport:
                        transports[idx] = new_transport
                        if hasattr(new_transport, "_reader"):
                            new_reader = new_transport._reader
                            serial_readers[idx] = new_reader
                            # Ensure reader uses current MQTT instance
                            if hasattr(new_reader, "mqtt"):
                                new_reader.mqtt = mqtt
                            # Update status display with new reader list
                            if status_display:
                                status_display.set_serial_ports(port_names, serial_readers)
                        # Reset watchdog timers
                        serial_readers[idx].last_packet_time = time.monotonic()
                        serial_readers[idx].last_processed_time = time.monotonic()
                    else:
                        # If restart failed, avoid tight loop
                        await asyncio.sleep(5.0)
                        continue
                
                await asyncio.sleep(1.0)
            except asyncio.CancelledError:
                break
            except Exception as e:
                print(f"Watchdog error on {port_name}: {e}", file=sys.stderr)
                await asyncio.sleep(5.0)

    for i in range(len(port_names)):
        watchdog_tasks.append(asyncio.create_task(port_watchdog(i)))
    
    try:
        # Keep running until shutdown event is set
        await shutdown_event.wait()
    except KeyboardInterrupt:
        # Fallback for Windows or if signal handler fails
        if not status:
            print("\nShutting down...")
        shutdown_event.set()
    finally:
        # Cancel watchdogs first to avoid races during shutdown
        for task in watchdog_tasks:
            task.cancel()
        await asyncio.gather(*watchdog_tasks, return_exceptions=True)
        await cleanup_resources(transports, port_names, mqtt, status_display, refresh_task, status)


async def cleanup_resources(transports: List, port_names: List[str], mqtt: MqttHandler, status_display, refresh_task, status: bool):
    """Clean up all resources: serial ports, tasks, status display, and MQTT connection"""
    # Close serial connections properly - let transport handle cleanup
    # Add delay between closing ports to avoid USB power fluctuations
    for i, transport in enumerate(transports):
        port_name = port_names[i] if i < len(port_names) else "unknown"
        try:
            if transport and hasattr(transport, 'close'):
                transport.close()
        except Exception as e:
            print(f"Error closing serial transport for {port_name}: {e}", file=sys.stderr)
        
        # Add 500ms delay between closing ports (skip after the last port)
        if i < len(transports) - 1:
            await asyncio.sleep(0.5)
    
    # Wait for transport cleanup to complete
    await asyncio.sleep(0.2)
    
    # Cancel all running tasks
    loop = asyncio.get_running_loop()
    tasks = [t for t in asyncio.all_tasks(loop) if t is not asyncio.current_task()]
    for task in tasks:
        task.cancel()
    
    # Wait for tasks to complete cancellation
    if tasks:
        await asyncio.gather(*tasks, return_exceptions=True)
    
    # Wait a bit more for everything to settle
    await asyncio.sleep(0.2)
    
    # Reset serial ports to default state using pyserial
    for port_name in port_names:
        try:
            ser = serial.Serial(port_name, timeout=0.1)
            ser.reset_input_buffer()
            ser.reset_output_buffer()
            ser.close()
            await asyncio.sleep(0.1)
        except Exception:
            pass  # Port might be gone or in use, ignore
    
    # Cancel status refresh task
    if refresh_task:
        refresh_task.cancel()
        try:
            await refresh_task
        except asyncio.CancelledError:
            pass
    
    # Clean up status display
    if status_display:
        status_display.cleanup()
    
    # Disconnect from MQTT
    try:
        await mqtt.disconnect()
    except Exception as e:
        print(f"Error disconnecting MQTT: {e}", file=sys.stderr)
    
    if not status:
        print("mdrop2 stopped.")


def main():
    """Main entry point"""
    parser = argparse.ArgumentParser(
        description="mdrop2 - Forward homeautomation protocol messages from serial to MQTT"
    )
    parser.add_argument(
        "ports",
        nargs="+",
        help="Serial port(s) to monitor (e.g., /dev/ttyUSB0 /dev/ttyUSB1)"
    )
    parser.add_argument(
        "--mqtt-host",
        default="localhost",
        help="MQTT broker hostname (default: localhost)"
    )
    parser.add_argument(
        "--mqtt-port",
        type=int,
        default=1883,
        help="MQTT broker port (default: 1883)"
    )
    parser.add_argument(
        "--baudrate",
        type=int,
        default=57600,
        help="Serial port baudrate (default: 57600)"
    )
    parser.add_argument(
        "--verbose",
        "-v",
        action="store_true",
        help="Enable verbose packet printing"
    )
    parser.add_argument(
        "--status",
        "-s",
        action="store_true",
        help="Enable status display mode (real-time device status)"
    )
    parser.add_argument(
        "--no-data-timeout",
        type=float,
        default=60.0,
        help="Timeout in seconds with no received packets before restarting the serial port (default: 60s)"
    )
    parser.add_argument(
        "--log-file",
        default="/tmp/mdrop.log",
        help="Log file path for output (default: /tmp/mdrop.log, use empty string to disable)"
    )
    
    args = parser.parse_args()
    
    # Set up log file if specified
    log_file_handle = None
    if args.log_file:
        try:
            # Open log file in append mode
            log_file_handle = open(args.log_file, 'a', buffering=1)  # Line buffered
            # Redirect stdout and stderr to log file
            sys.stdout = log_file_handle
            sys.stderr = log_file_handle
        except Exception as e:
            print(f"Warning: Could not open log file {args.log_file}: {e}", file=sys.stderr)
            log_file_handle = None
    
    # Verify all serial ports exist and are accessible
    failed_ports = []
    for port in args.ports:
        if not os.path.exists(port):
            failed_ports.append(f"{port} (does not exist)")
            continue
        if not os.access(port, os.R_OK | os.W_OK):
            failed_ports.append(f"{port} (no permission)")
            continue
    
    if failed_ports:
        print("Error: Could not verify all serial ports:", file=sys.stderr)
        for port_error in failed_ports:
            print(f"  - {port_error}", file=sys.stderr)
        print("Exiting - all serial ports must be accessible", file=sys.stderr)
        sys.exit(1)
    
    print(f"Verified all {len(args.ports)} serial port(s) are accessible")
    
    # Acquire all serial ports before running main_async
    # We need to do this in the same event loop that will run main_async
    # because transports are tied to their event loop
    async def run_with_ports():
        """Acquire ports first, then run main_async in the same event loop"""
        # Initialize temporary MQTT handler for port acquisition
        client_name = f"mdrop{getpid()}"
        mqtt_temp = MqttHandler(broker_host=args.mqtt_host, broker_port=args.mqtt_port, verbose=args.verbose, client_id=client_name)
        
        try:
            transports, port_names, serial_readers = await acquire_all_serial_ports(args.ports, args.baudrate, mqtt_temp)
            print(f"Successfully acquired all {len(transports)} serial port(s)")
        except Exception as e:
            import traceback
            error_msg = f"Error acquiring serial ports: {e}\n{traceback.format_exc()}"
            print(error_msg, file=sys.stderr)
            print("Exiting - all serial ports must be acquired successfully", file=sys.stderr)
            raise
        
        # Now run main_async with the acquired ports
        await main_async(
            transports,
            port_names,
            serial_readers,
            args.mqtt_host, 
            args.mqtt_port,
            args.baudrate,
            args.no_data_timeout,
            args.verbose,
            args.status
        )
    
    # Run everything in a single event loop
    try:
        asyncio.run(run_with_ports())
    except KeyboardInterrupt:
        print("\nInterrupted by user")
        if log_file_handle:
            log_file_handle.close()
        sys.exit(0)
    except Exception as e:
        import traceback
        error_msg = f"Error: {e}\n{traceback.format_exc()}"
        print(error_msg, file=sys.stderr)
        if log_file_handle:
            log_file_handle.close()
        sys.exit(1)
    finally:
        # Restore stdout/stderr and close log file
        if log_file_handle:
            sys.stdout = sys.__stdout__
            sys.stderr = sys.__stderr__
            log_file_handle.close()


if __name__ == "__main__":
    main()

