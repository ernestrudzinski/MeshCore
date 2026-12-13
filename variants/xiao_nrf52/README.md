# SSD1309 OLED with XIAO nRF52840 and Wio-SX1262

The `Xiao_nrf52_companion_radio_ble_ssd1309` target uses a 2.42-inch, 128 × 64 SSD1309 OLED over I²C. It keeps the Wio-SX1262 chip select on XIAO D4 and the Wio K1 user button on D0.

## Display wiring

Set the display's interface jumpers to `BS1=1` and `BS2=0`. Number the pins from left to right with the screen facing you and the header above it.

| OLED pin | Connection |
| --- | --- |
| 1 `VSS` and 20 `FG` | GND |
| 2 `VDD` | 3.3 V |
| 4 `A0` | GND, selecting I²C address `0x3C` |
| 7 `DB0` | XIAO D6 (SCL) |
| 8 `DB1` and 9 `DB2` | Join both pins to XIAO D7 (SDA) |
| 15 `/CS` | Low in I²C mode. Check whether the board already pulls it low. |
| 16 `/RESET` | XIAO NFC1 pad (P0.09, `PIN_NFC1` in firmware) |

Pull up SCL and SDA separately to 3.3 V. The tested wiring uses 4.5 kΩ per line, made from three 1.5 kΩ resistors in series. The target uses a 100 kHz I²C clock.

The target configures the NFC pins as GPIO in UICR. The first boot may restart the XIAO when this setting is written. NFC is unavailable with that setting.

[Display module manual](https://joy-it.net/files/files/Produkte/COM-OLED2.42/COM-OLED2.42_Manual_2024-03-20.pdf#page=7) · [SSD1309 I²C circuit](https://support.newhavendisplay.com/hc/en-us/article_attachments/4414433936535#page=59) · [XIAO pin map](https://wiki.seeedstudio.com/XIAO_BLE/#hardware-overview)

## Build and check

```sh
pio run -e Xiao_nrf52_companion_radio_ble_ssd1309 -t create_uf2
```

The build produces `.pio/build/Xiao_nrf52_companion_radio_ble_ssd1309/firmware.uf2`.

After flashing, check that the boot logo appears and the Companion status screen follows. With battery power, let the screen blank after about 15 seconds and press K1 once to check that it wakes. The screen stays on while powered by USB.

## Optional Back button for the pager target

Connect a normally open momentary switch between the XIAO NFC2 pad (P0.10) and GND. The firmware enables the input pull-up.

Build with `pio run -e Xiao_nrf52_companion_radio_ble_ssd1309_pager -t create_uf2`. A short Back press selects the previous page or message. Hold Back for about one second to return to Status. A press while the display is off wakes it.

### Oscar Pager enclosure layout

Place both buttons along the bottom edge below the OLED. Put **Back** (P0.10/NFC2) on the left and **Next / OK** (K1 on D0) on the right. A short K1 press advances and a long K1 press selects the current item.

For a future menu update, align the on-screen button hints with the two physical buttons along the bottom of the display.
