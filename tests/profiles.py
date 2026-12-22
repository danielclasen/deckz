"""Check ESPHome's expanded config against the physical board wiring."""

from pathlib import Path
import sys

import yaml


def check_shared(config):
    assert config["esp32"]["framework"]["sdkconfig_options"]["CONFIG_USB_HOST_HW_BUFFER_BIAS_IN"] == "y"
    assert config["psram"]["mode"] == "octal"
    assert config["logger"]["hardware_uart"] == "UART0"
    assert config["deck_bridge"]["id"] == "bridge"
    assert config["web_server"]["auth"]["type"] == "digest"
    assert "Display state" in {item.get("name") for item in config["text_sensor"]}
    controls = {item["name"]: item for item in config["switch"]}
    for name in ("Satellite bitmap cache preview", "Keep surface without USB"):
        assert controls[name]["restore_mode"] == "RESTORE_DEFAULT_OFF"
    formats = next(item for item in config["select"] if item["name"] == "Satellite bitmap format")
    assert formats["options"] == ["Auto", "RGB", "PNG", "WebP"]
    assert formats["initial_option"] == "Auto"
    assert {"Companion locked", "Bitmap cache active"} <= {item["name"] for item in config["binary_sensor"]}
    assert [b["name"] for b in config["button"] if b["name"].startswith("Tap ")] == [
        f"Tap {n:02}" for n in range(1, 16)
    ]


def check_ethernet(config):
    assert "wifi" not in config and "captive_portal" not in config
    assert config["api"]["reboot_timeout"] == "0s"
    assert config["api"]["encryption"]["key"]
    assert any(t["platform"] == "ethernet_info" for t in config["text_sensor"])
    lan = config["ethernet"]
    assert lan["type"] == "W5500"
    # Waveshare ESP32-S3-ETH schematic, GPIO assignment table.
    pins = {"reset": 9, "interrupt": 10, "mosi": 11, "miso": 12, "clk": 13, "cs": 14}
    for signal, expected in pins.items():
        pin = lan[signal + "_pin"]
        number = pin["number"] if isinstance(pin, dict) else pin
        assert int(number) == expected, signal


def main():
    entry, output = sys.argv[1:]
    # BaseLoader also accepts the redacted !secret tags from esphome config.
    config = yaml.load(Path(output).read_text(), Loader=yaml.BaseLoader)
    check_shared(config)
    assert config["esphome"]["name"] == Path(entry).stem
    has_rssi = any(s["platform"] == "wifi_signal" for s in config["sensor"])
    if entry == "deckz-eth.yaml":
        assert not has_rssi
        check_ethernet(config)
    else:
        assert has_rssi and "wifi" in config and "ethernet" not in config
        assert config["wifi"]["power_save_mode"].lower() == "none"
        assert "captive_portal" in config
    print(f"PASS: {entry} hardware and network configuration")


if __name__ == "__main__":
    main()
