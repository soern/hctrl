                                                  
                                                    +-----+
                                       +------------| USB |------------+
                                       |            +-----+            |
                   Relais 11 <--  B5   | [ ]D13/SCK        MISO/D12[ ] |   B4  --> Relais 10
                                       | [ ]3.3V           MOSI/D11[ ]~|   B3  --> Relais 9
                                       | [ ]V.ref     ___    SS/D10[ ]~|   B2  --> Relais 8
                RS485_TX_INV <--  C0   | [ ]A0       / N \       D9[ ]~|   B1  --> Relais 7
                       1wire <->  C1   | [ ]A1      /  A  \      D8[ ] |   B0  --> Relais 6
                   Relais 12 <--  C2   | [ ]A2      \  N  /      D7[ ] |   D7  --> Relais 5
                   Relais 13 <--  C3   | [ ]A3       \_0_/       D6[ ]~|   D6  --> Relais 4
                   Relais 14 <--  C4   | [ ]A4/SDA               D5[ ]~|   D5  --> Relais 3 / Dim 3
                   Relais 15 <--  C5   | [ ]A5/SCL               D4[ ] |   D4  --> Relais 2 / Dim 2
                                       | [ ]A6              INT1/D3[ ]~|   D3  --> Relais 1 / Dim 1
                                       | [ ]A7              INT0/D2[ ] |   D2  --> Relais 0 / Dim 0
                                       | [ ]5V                  GND[ ] |     
                                  C6   | [ ]RST                 RST[ ] |   C6
                                       | [ ]GND   5V MOSI GND   TX1[ ] |   D0
                                       | [ ]Vin   [ ] [ ] [ ]   RX1[ ] |   D1
                                       |          [ ] [ ] [ ]          |
                                       |          MISO SCK RST         |
                                       | NANO-V3                       |
                                       +-------------------------------+








http://busyducks.com/ascii-art-arduinos
