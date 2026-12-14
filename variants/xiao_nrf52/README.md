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

## Oscar Pager with two buttons and a buzzer

The `Xiao_nrf52_companion_radio_ble_ssd1309_pager` target uses the following wiring.

| Signal | Connection |
| --- | --- |
| Left button, Back | Normally open switch between NFC2 (P0.10) and GND |
| Right button, Next / OK | Normally open switch between NFC1 (P0.09) and GND |
| Passive buzzer | XIAO D0 (P0.02) drives the transistor circuit |
| OLED pin 16 `/RESET` | External RC power-on reset |

Isolate the Wio board's original K1 connection to D0 before using D0 as an output. The SSD1309 I²C wiring is the same as in the table above. Place both buttons along the bottom edge below the OLED.

Build with `pio run -e Xiao_nrf52_companion_radio_ble_ssd1309_pager -t create_uf2`. A short Back press selects the previous item or page. Hold Back to return to Status. A short Next press advances and a long Next press selects the current item. A press while the display is off wakes it.

Triple-click Next / OK to toggle the buzzer. Incoming messages sound while the pager has no Companion connection.

### Send a channel message from Oscar Pager

Open **Menu → Kanały**, select a saved channel, then select a message template. The confirmation screen shows the channel name and the message below it. Hold **Dalej / OK** to send, or press **Wstecz** to return to the templates. **Wysłano** means the pager queued the packet for transmission. Check receipt on another node subscribed to the same channel.

The channel list and confirmation screen prefix the default public and standard hashtag channels with `#`. A padlock marks a channel configured with its own shared key. New messages from these channels show the padlock in **Skrzynka** and in the open message header. The pager stores the marker with the message in its versioned QSPI history. The current firmware reads the earlier history format, where channel entries display `#`.
