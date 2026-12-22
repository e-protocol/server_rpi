#ifndef DEFINES_H
#define DEFINES_H

/**
 * Description: Master-server to operate RS485 devices and communicate with PC over Ethernet
 * Version:     1.0
 * Author:      E-protocol
 */

#include "auto_struct.hpp"
#include <cstddef>

//Configs
//-----------------------------------------------
#define MAIN_CONFIG_FILE     "main_config.json"
#define MAIN_CONFIG_PATH     "."
#define DEV_CONFIG_FILE      "dev_config.json"
#define DEV_CONFIG_PATH      "."

//Server
//-----------------------------------------------
#define MAX_EVENT               100
#define SERVER_TIMEOUT          100

struct ServerConfig
{
    char name[64];
    char ip[64];
    int port = 0;
};

//UART
//-----------------------------------------------
struct UartConfig
{
    char serial_port[64];
    int de_pin = -1;
    size_t req_interval = 0;
    size_t baudrate = 0;    
};

struct DeviceSlot
{
    uint32_t name_hash;
    uint8_t addr;
    AutoStruct auto_struct;
};

inline std::vector<DeviceSlot> g_devices;


#endif /*DEFINES_H*/