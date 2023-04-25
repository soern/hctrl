                                                  
                                                    +-----+
                                       +------------| USB |------------+
                                       |            +-----+            |
                        LED  <--  B5   | [ ]D13/SCK        MISO/D12[ ] |   B4  --> SW select 5
                                       | [ ]3.3V           MOSI/D11[ ]~|   B3  --> SW select 4
                                       | [ ]V.ref     ___    SS/D10[ ]~|   B2  --> SW select 3
                 SW select 6 <--  C0   | [ ]A0       / N \       D9[ ]~|   B1  --> SW select 2
                 SW select 7 <--  C1   | [ ]A1      /  A  \      D8[ ] |   B0  --> SW select 1
                      1 Wire <->  C2   | [ ]A2      \  N  /      D7[ ] |   D7  --> SW select 0  
              RS485 TX / ~RX <->  C3   | [ ]A3       \_0_/       D6[ ]~|   D6  <-- SW in 3, PCINT 22  
                                  C4   | [ ]A4/SDA               D5[ ]~|   D5  <-- SW in 2, PCINT 21
                                  C5   | [ ]A5/SCL               D4[ ] |   D4  <-- SW in 1, PCINT 20
                                       | [ ]A6              INT1/D3[ ]~|   D3  <-- SW in 0, PCINT 19
                                       | [ ]A7              INT0/D2[ ] |   D2  
                                       | [ ]5V                  GND[ ] |     
                                  C6   | [ ]RST                 RST[ ] |   C6
                                       | [ ]GND   5V MOSI GND   TX1[ ] |   D0
                                       | [ ]Vin   [ ] [ ] [ ]   RX1[ ] |   D1
                                       |          [ ] [ ] [ ]          |
                                       |          MISO SCK RST         |
                                       | NANO-V3                       |
                                       +-------------------------------+








Image source: http://busyducks.com/ascii-art-arduinos
