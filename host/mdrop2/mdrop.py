#!/usr/bin/env python3
import asyncio
import serial_asyncio
import sys
import logging
import argparse
from asyncio import Queue
from lib.hctrl_structures import

class SerialReader(asyncio.Protocol):
    def __init__(self, queue):
        self.queue = queue

    def connection_made(self, transport):
        self.transport = transport

    def data_received(self, data):
        # Forward data to the queue
        asyncio.ensure_future(self.queue.put(data))

    def connection_lost(self, exc):
        print("Serial connection lost")

async def handle_serial_input(queue):
    while True:
        # Wait for data from the serial interfaces
        data = await queue.get()
        if data is None:  # Shutdown signal
            continue
        print(f"Received data: {data.decode().strip()}")  # Echo the data

async def main(serial_ports):
    queue = Queue()

    tasks = []
    # Set up serial readers for each port
    for port in serial_ports:
        loop = asyncio.get_running_loop()
        coro = serial_asyncio.create_serial_connection(loop, lambda: SerialReader(queue), port, baudrate=57600)
        task = loop.create_task(coro)
        tasks.append(task)

    # Start handling incoming data
    handler_task = asyncio.create_task(handle_serial_input(queue))

    # Wait for all serial tasks to finish
    await asyncio.gather(*tasks)
    await queue.put(None)  # Signal to terminate the handler
    await handler_task

if __name__ == "__main__":
    logging.basicConfig(filename='myapp.log', level=logging.INFO)
    # List of serial ports to listen to
    serial_ports = ['/dev/ttyUSB0']  # Change as needed
    
    argp = argparse.ArgumentParser()
    argp.add_argument("-v", "--verbose", action="store_true", help="increase output verbosity")
    argp.add_argument("-s", "--serial", default="/dev/ttyUSB0", help="serial device")

    args = argp.parse_args()

    if args.verbose:
        logger.setLevel(logging.DEBUG)
        logger.debug("verbose logging enabled")

    asyncio.run(main(serial_ports))
