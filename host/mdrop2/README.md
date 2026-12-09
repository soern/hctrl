# mdrop2

Python daemon for forwarding homeautomation protocol messages from serial interfaces to MQTT broker.

This is a Python reimplementation of the C `mdrop` daemon that supports:
- Multiple serial interfaces simultaneously
- Asynchronous operation
- Same MQTT topic structure as the original mdrop

## Installation

Install dependencies:

```bash
pip install -r requirements.txt
```

## Usage

```bash
python3 mdrop2.py /dev/ttyUSB0 /dev/ttyUSB1 --mqtt-host 192.168.178.22 --mqtt-port 1883
```

### Arguments

- `ports`: One or more serial ports to monitor (e.g., `/dev/ttyUSB0 /dev/ttyUSB1`)
- `--mqtt-host`: MQTT broker hostname (default: `localhost`)
- `--mqtt-port`: MQTT broker port (default: `1883`)
- `--baudrate`: Serial port baudrate (default: `57600`)

## MQTT Topics

The daemon publishes messages to MQTT using the same topic structure as mdrop:

- **Switch status**: `rs485/{device_id:02x}/sw/{sw_group}/{sw_id}`
  - Values: `"press"` or `"release"`
  
- **Temperature**: `rs485/{device_id:02x}/temperature/{sensor_index}`
  - Values: Temperature in Celsius as float string (e.g., `"23.4500"`)

- **Firmware version** (only after a FWVER query, e.g. `tools/fwver.py`):
  `rs485/{device_id:02x}/fwver`
  - Value: JSON, e.g. `{"major": 1, "minor": 2, "git": "ab12cd3+"}` (`+` = dirty tree, `unknown` = built outside git)

## Protocol

The daemon implements the homeautomation protocol defined in `common/protocol.h` and `common/homectrl_common.h`:

- Packets have a 4-byte header with preamble (0xAA), source ID, type, and CRC8
- CRC8 is calculated over the entire packet with the CRC field set to 0
- Packet length is variable and determined by packet type
- Supported packet types:
  - `ha_type_swstat` (0x5a): Switch status
  - `ha_type_temp` (0xa5): Temperature readings
  - `ha_type_devinfo` (0xD1): Device information
  - Debug and bootloader packets

## Architecture

- `protocol_ctypes.py`: ctypes structures for protocol definitions
- `crc8.py`: CRC8-CCITT implementation
- `hctrl_protocol.py`: Protocol handler for parsing and validating packets
- `mqtt_handler.py`: MQTT message formatting and publishing
- `mdrop2.py`: Main daemon with async serial and MQTT handling

