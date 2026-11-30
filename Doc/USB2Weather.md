# Fine Offset weather station reader

`Tools/USB2Weather` reads one current observation from a Fine Offset console
on AmigaOS. It uses USB ID `1941:8021`, HID interface zero, and interrupt IN
endpoint `81`. The console remains in its current configuration.

```text
USB2Weather
USB2Weather DEVICE 1
USB2Weather SOLAR
```

The default selects the first matching interface and displays indoor and
outdoor temperature and humidity, absolute pressure, wind speed and direction,
and the rain counter. `DEVICE` selects a zero-based index. Use `SOLAR` for
WH3080-style consoles with 20-byte records to include illuminance and UV index.
The rain counter reports cumulative bucket tips converted to millimetres.

Other hardware shares the USB ID. Use the tool with a Fine Offset weather
console. A successful read requires two matching observations at the console's
current record address. Missing sensor values appear as `unavailable`.

[WeeWX USB transport](https://github.com/weewx/weewx/blob/master/src/weewx/drivers/fousb.py#L1099-L1111) · [pywws record layout](https://github.com/jim-easterbrook/pywws/blob/master/src/pywws/weatherstation.py#L748-L770)
