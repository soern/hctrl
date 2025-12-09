"""
Serial port management functions for acquiring and setting up serial readers.
"""
import asyncio
import os
import sys
import serial_asyncio
from typing import List, Optional, Tuple
from .hctrl_protocol import HctrlProtocol
from .mqtt_handler import MqttHandler
from .serial_reader import SerialReader


async def setup_serial_reader(
    loop: asyncio.AbstractEventLoop,
    port: str,
    baudrate: int,
    mqtt: MqttHandler,
) -> Optional[asyncio.Transport]:
    """Set up a serial reader for a given port"""
    # Check if port exists
    if not os.path.exists(port):
        print(f"Error: Serial port {port} does not exist.", file=sys.stderr)
        return None
    
    # Check if we have permission to access the port
    if not os.access(port, os.R_OK | os.W_OK):
        print(f"Error: No permission to access {port}. Try running with sudo or add user to dialout group.", file=sys.stderr)
        return None
    
    # Try to open the port (single attempt - if it fails, it won't work)
    try:
        # Create a factory function that creates a new protocol instance
        # (serial_asyncio may call this multiple times, so we need a fresh instance each time)
        def protocol_factory():
            protocol = HctrlProtocol()
            reader = SerialReader(protocol, mqtt, port)
            return reader
        
        # Install a custom exception handler to catch FileExistsError in callbacks
        # (serial_asyncio has a bug where it tries to register the FD twice)
        original_exception_handler = loop.get_exception_handler()
        file_exists_error_caught = False
        
        def exception_handler(loop, context):
            nonlocal file_exists_error_caught
            exception = context.get('exception')
            # Check for FileExistsError - this is a known serial_asyncio bug where it tries to register the FD twice
            # During serial port opening, any FileExistsError is likely this bug
            if isinstance(exception, FileExistsError):
                # Suppress this error - it's a known bug and the connection still works
                file_exists_error_caught = True
                # Don't call the original handler - just suppress it silently
                return
            # Call original handler for other exceptions
            if original_exception_handler:
                original_exception_handler(loop, context)
            else:
                loop.default_exception_handler(context)
        
        loop.set_exception_handler(exception_handler)
        
        # Temporarily redirect stderr to suppress the traceback from the serial_asyncio bug
        # (Python prints the traceback before calling the exception handler)
        import io
        from contextlib import redirect_stderr
        
        stderr_buffer = io.StringIO()
        
        try:
            with redirect_stderr(stderr_buffer):
                transport, protocol = await serial_asyncio.create_serial_connection(
                    loop,
                    protocol_factory,
                    port,
                    baudrate=baudrate
                )
                
                # Give the connection a moment to fully establish (callbacks may run asynchronously)
                await asyncio.sleep(0.1)
        finally:
            # Restore original exception handler
            loop.set_exception_handler(original_exception_handler)
            
            # Check stderr for the FileExistsError - if it's there and we caught it, suppress it
            stderr_content = stderr_buffer.getvalue()
            if file_exists_error_caught and 'FileExistsError' in stderr_content:
                # We caught the error via the exception handler, so suppress the traceback
                pass
            elif stderr_content:
                # Some other error was printed, restore it
                sys.stderr.write(stderr_content)
        
        # Store reader reference in transport for later access
        transport._reader = protocol
        print(f"Started serial reader for {port} at {baudrate} baud")
        return transport
    except PermissionError as e:
        print(f"Error: Permission denied accessing {port}. Try running with sudo or add user to dialout group.", file=sys.stderr)
        return None
    except FileNotFoundError as e:
        print(f"Error: Serial port {port} not found. It may have been disconnected.", file=sys.stderr)
        return None
    except OSError as e:
        print(f"Error: OS error opening {port}: {e}", file=sys.stderr)
        return None
    except Exception as e:
        print(f"Error: Failed to open serial port {port}: {e}", file=sys.stderr)
        return None


async def acquire_all_serial_ports(serial_ports: List[str], baudrate: int, mqtt: MqttHandler) -> Tuple[List, List, List]:
    """
    Acquire all serial ports synchronously.
    Returns (transports, port_names, serial_readers) if all ports acquired successfully,
    or raises an exception if any port cannot be acquired.
    """
    loop = asyncio.get_running_loop()
    transports = []
    port_names = []
    serial_readers = []
    
    for i, port in enumerate(serial_ports):
        transport = await setup_serial_reader(loop, port, baudrate, mqtt)
        if transport:
            transports.append(transport)
            port_names.append(port)
            if hasattr(transport, '_reader'):
                serial_readers.append(transport._reader)
        else:
            # Close any already opened ports
            for t in transports:
                try:
                    if hasattr(t, 'close'):
                        t.close()
                except Exception:
                    pass
            raise RuntimeError(f"Failed to acquire serial port: {port}")
        
        # Add delay between port acquisitions (except after the last port)
        if i < len(serial_ports) - 1:
            await asyncio.sleep(1.0)
    
    if len(transports) != len(serial_ports):
        # Close any opened ports
        for t in transports:
            try:
                if hasattr(t, 'close'):
                    t.close()
            except Exception:
                pass
        raise RuntimeError(f"Only {len(transports)} of {len(serial_ports)} serial port(s) acquired")
    
    return transports, port_names, serial_readers

