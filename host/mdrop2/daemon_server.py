"""
Socket server for mdrop2 daemon - allows clients to attach and view status/verbose output.
"""
import asyncio
import json
import os
import socket
import sys
from typing import Optional, List, Dict
from collections import deque
from status_display import StatusDisplay


class DaemonServer:
    """Socket server for daemon status/verbose access"""
    
    def __init__(self, socket_path: str, status_display: Optional[StatusDisplay] = None, verbose_buffer_size: int = 1000, max_clients: int = 10):
        self.socket_path = socket_path
        self.status_display = status_display
        self.verbose_buffer = deque(maxlen=verbose_buffer_size)  # Circular buffer for verbose messages
        self.server = None
        self.clients = set()
        self.verbose_enabled = False
        self.max_clients = max_clients  # Maximum concurrent connections
    
    def add_verbose_message(self, message: str):
        """Add a verbose message to the buffer"""
        if self.verbose_enabled:
            self.verbose_buffer.append({
                'message': message,
                'timestamp': asyncio.get_event_loop().time()
            })
            # Also broadcast to connected clients
            self._broadcast_verbose(message)
    
    def _broadcast_verbose(self, message: str):
        """Broadcast verbose message to all connected clients"""
        if self.clients:
            data = json.dumps({'type': 'verbose', 'message': message}) + '\n'
            disconnected = set()
            for writer in self.clients:
                try:
                    writer.write(data.encode('utf-8'))
                except Exception:
                    disconnected.add(writer)
            # Remove disconnected clients
            for writer in disconnected:
                self.clients.discard(writer)
                try:
                    writer.close()
                except Exception:
                    pass
    
    async def handle_client(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
        """Handle a client connection"""
        client_addr = writer.get_extra_info('peername')
        
        # Check connection limit
        if len(self.clients) >= self.max_clients:
            error_msg = json.dumps({'type': 'error', 'message': 'Maximum number of connections reached'}) + '\n'
            writer.write(error_msg.encode('utf-8'))
            await writer.drain()
            writer.close()
            await writer.wait_closed()
            return
        
        self.clients.add(writer)
        
        try:
            # Send welcome message
            welcome = json.dumps({'type': 'welcome', 'message': 'Connected to mdrop2 daemon'}) + '\n'
            writer.write(welcome.encode('utf-8'))
            await writer.drain()
            
            while True:
                # Read command from client with timeout (30 seconds)
                try:
                    line = await asyncio.wait_for(reader.readline(), timeout=30.0)
                except asyncio.TimeoutError:
                    # Client idle timeout
                    timeout_msg = json.dumps({'type': 'error', 'message': 'Connection timeout'}) + '\n'
                    writer.write(timeout_msg.encode('utf-8'))
                    await writer.drain()
                    break
                
                if not line:
                    break
                
                try:
                    command = line.decode('utf-8').strip()
                    
                    # Input validation: limit command length
                    if len(command) > 1024:
                        error_msg = json.dumps({'type': 'error', 'message': 'Command too long (max 1024 bytes)'}) + '\n'
                        writer.write(error_msg.encode('utf-8'))
                        await writer.drain()
                        continue
                    
                    await self._handle_command(writer, command)
                except UnicodeDecodeError:
                    error_msg = json.dumps({'type': 'error', 'message': 'Invalid UTF-8 encoding'}) + '\n'
                    writer.write(error_msg.encode('utf-8'))
                    await writer.drain()
                except Exception as e:
                    error_msg = json.dumps({'type': 'error', 'message': str(e)}) + '\n'
                    writer.write(error_msg.encode('utf-8'))
                    await writer.drain()
        
        except Exception as e:
            # Client disconnected or error
            pass
        finally:
            self.clients.discard(writer)
            try:
                writer.close()
                await writer.wait_closed()
            except Exception:
                pass
    
    async def _handle_command(self, writer: asyncio.StreamWriter, command: str):
        """Handle a command from client"""
        parts = command.split(' ', 1)
        cmd = parts[0].lower()
        args = parts[1] if len(parts) > 1 else ''
        
        if cmd == 'status':
            # Send current status display
            if self.status_display:
                status_data = self.status_display.get_status_dict()
                response = json.dumps({'type': 'status', 'data': status_data}) + '\n'
            else:
                response = json.dumps({'type': 'status', 'data': None, 'message': 'Status display not enabled'}) + '\n'
            writer.write(response.encode('utf-8'))
            await writer.drain()
        
        elif cmd == 'verbose':
            # Send verbose buffer or enable streaming
            if args == 'stream':
                # Enable streaming for this client (already handled by add_verbose_message)
                response = json.dumps({'type': 'verbose_stream', 'message': 'Verbose streaming enabled'}) + '\n'
            else:
                # Send recent verbose messages
                messages = list(self.verbose_buffer)
                response = json.dumps({'type': 'verbose_history', 'messages': messages}) + '\n'
            writer.write(response.encode('utf-8'))
            await writer.drain()
        
        elif cmd == 'help':
            help_text = """Available commands:
  status          - Get current device status
  verbose         - Get recent verbose messages
  verbose stream  - Enable streaming of verbose messages
  help            - Show this help message
"""
            response = json.dumps({'type': 'help', 'message': help_text}) + '\n'
            writer.write(response.encode('utf-8'))
            await writer.drain()
        
        else:
            error_msg = json.dumps({'type': 'error', 'message': f'Unknown command: {cmd}'}) + '\n'
            writer.write(error_msg.encode('utf-8'))
            await writer.drain()
    
    async def start(self, socket_uid: int = None, socket_gid: int = None):
        """Start the socket server"""
        # Remove socket file if it exists
        if os.path.exists(self.socket_path):
            try:
                os.remove(self.socket_path)
            except Exception:
                pass
        
        # Note: asyncio.start_unix_server() internally calls asyncio.get_running_loop()
        # After daemonization, get_running_loop() may fail, but it should be patched
        # in mdrop2.py to return the correct loop. If it still fails, try to get the loop
        # explicitly and pass it (though start_unix_server doesn't accept a loop parameter
        # in Python 3.11+, so we rely on the patch)
        try:
            self.server = await asyncio.start_unix_server(
                self.handle_client,
                self.socket_path
            )
        except RuntimeError as e:
            if "no running event loop" in str(e):
                # The patch didn't work - try to get the loop from current task
                try:
                    current_task = asyncio.current_task()
                    if current_task:
                        loop = current_task.get_loop()
                        # Try again - the patch should work now
                        self.server = await asyncio.start_unix_server(
                            self.handle_client,
                            self.socket_path
                        )
                    else:
                        raise
                except Exception:
                    raise RuntimeError(f"Failed to start unix server after daemonization: {e}. Event loop patch may not be working.")
            else:
                raise
        
        # Set socket ownership and permissions (will be done by caller if needed)
        # Permissions are set in mdrop2.py after server starts
    
    async def stop(self):
        """Stop the socket server"""
        # Close all client connections
        for writer in list(self.clients):
            try:
                writer.close()
                await writer.wait_closed()
            except Exception:
                pass
        
        if self.server:
            self.server.close()
            await self.server.wait_closed()
        
        # Remove socket file
        if os.path.exists(self.socket_path):
            try:
                os.remove(self.socket_path)
            except Exception:
                pass

