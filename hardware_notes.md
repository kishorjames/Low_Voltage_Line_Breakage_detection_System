# Hardware Integration Notes

## Receiver GPIO mapping

The initial receiver firmware uses:

- LoRa SCK: GPIO12
- LoRa MISO: GPIO13
- LoRa MOSI: GPIO11
- LoRa NSS: GPIO10
- LoRa RESET: GPIO9
- LoRa DIO0: GPIO14
- Alert LED: GPIO2
- Relay-interface logic output: GPIO4

These are inherited from the supplied prototype firmware. Confirm against the exact ESP32 module and schematic. On many classic ESP32 modules GPIO6–GPIO11 connect to SPI flash and are not available as general-purpose pins.

## Relay interface

GPIO4 is a logic signal only. Do not connect a relay coil directly to the ESP32. Use a transistor/MOSFET relay driver or a suitable driver IC, correct coil supply, flyback suppression for DC coils, and isolation/protection appropriate to the application. Confirm whether the 8051 input is 5 V logic and select a compatible interface.

## Decoupling

Use local 100 nF ceramic bypassing near IC/module supply pins and suitable bulk capacitance (for example, 10 µF) near power entry points. Check capacitor polarity, voltage rating, regulator stability requirements and layout return paths.

## Safety

This is a low-voltage academic prototype. Do not attach it to live distribution conductors or use it as the sole protection system.
