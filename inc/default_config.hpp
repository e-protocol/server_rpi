#ifndef DEFAULT_CONFIG_H
#define DEFAULT_CONFIG_H

#include <string_view>

inline constexpr std::string_view DEFAULT_MAIN_CONFIG = R"json(
{
  "rs485": {
    "serial_port": "/dev/ttyAMA0",
    "de_pin": 17,
    "req_interval": 5,
    "baudrate": 115200
  },
  "servers": [
    {
      "name": "Server1",
      "ip": "192.168.0.10",
      "port": 4447
    },
    {
      "name": "Server2",
      "ip": "192.168.0.11",
      "port": 4448
    },
    {
      "name": "Server3",
      "ip": "192.168.0.12",
      "port": 4449
    }
  ]
}
)json";

inline constexpr std::string_view DEFAULT_DEV_CONFIG = R"json(
{
    "devices": [
    {
      "name": "Dev1",
      "addr": 1,
      "fields": [
        { "name": "val", "type": "uint16" },
        { "name": "num", "type": "float" },
        { "name": "b",   "type": "int8" }
      ]
    },
    {
      "name": "Dev2",
      "addr": 2,
      "fields": [
        { "name": "status", "type": "uint8" },
        { "name": "counter", "type": "uint32" }
      ]
    }
  ]
}
)json";

#endif /*DEFAULT_CONFIG_H*/