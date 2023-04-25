                                                  
                                                    +-----+
                                       +------------| USB |------------+
                                       |            +-----+            |
          PIN N.7 (int. LED) <--  B5   | [ ]D13/SCK        MISO/D12[ ] |   B4  --> PIN N.9
                                       | [ ]3.3V           MOSI/D11[ ]~|   B3  --> PIN N.8
                                       | [ ]V.ref     ___    SS/D10[ ]~|   B2  --> PIN N.6
                 RS485 INVTX <--  C0   | [ ]A0       / N \       D9[ ]~|   B1  --> PIN S.9
                 1Wire (NC)  <--  C1   | [ ]A1      /  A  \      D8[ ] |   B0  --> PIN S.8
                 PIN N.5     <--  C2   | [ ]A2      \  N  /      D7[ ] |   D7  --> PIN S.7
                 PIN N.4     <--  C3   | [ ]A3       \_0_/       D6[ ]~|   D6  --> Dim 3 / PIN S.5
                 PIN N.3     <--  C4   | [ ]A4/SDA               D5[ ]~|   D5  --> PIN S.6
                 PIN N.2     <--  C5   | [ ]A5/SCL               D4[ ] |   D4  --> Dim 2 / PIN S.4
                                       | [ ]A6              INT1/D3[ ]~|   D3  --> Dim 0 / PIN S.2
                                       | [ ]A7              INT0/D2[ ] |   D2  --> Dim 1 / PIN S.3
                                       | [ ]5V                  GND[ ] |     
                                  C6   | [ ]RST                 RST[ ] |   C6
                                       | [ ]GND   5V MOSI GND   TX1[ ] |   D0
                                       | [ ]Vin   [ ] [ ] [ ]   RX1[ ] |   D1
                                       |          [ ] [ ] [ ]          |
                                       |          MISO SCK RST         |
                                       | NANO-V3                       |
                                       +-------------------------------+








Image source: http://busyducks.com/ascii-art-arduinos



SUPPORTED COMMANDS:

homectrl_pkt_relaisset_t:
	Relais setting, 1 or 2 relais
homectrl_pkt_dimset_t
	Dimmer setting
