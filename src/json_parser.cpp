#include "json_parser.h"
#include "default_config.hpp"
#include "fast_tcp/inc/log.hpp"

bool JsonParser::Init()
{
    nlohmann::json main_json;
    if(!LoadOrDefault(MAIN_CONFIG_PATH, MAIN_CONFIG_FILE, DEFAULT_MAIN_CONFIG, main_json)) return false;
    if(!ParseMainConfig(main_json)) return false;

    nlohmann::json dev_json;
    if(!LoadOrDefault(DEV_CONFIG_PATH, DEV_CONFIG_FILE, DEFAULT_DEV_CONFIG, dev_json)) return false;
    if(!ParseDevConfig(dev_json)) return false;

    return true;
}

bool JsonParser::LoadOrDefault(const char* file_path, const char* file_name, std::string_view default_cfg, nlohmann::json& out_json)
{
    if(!LoadJsonFromFile(file_path, file_name, out_json))
    {
        Log::Write("Warning: using default settings for %s", file_name);
        try 
        { 
            out_json = nlohmann::json::parse(default_cfg); 
            std::error_code ec;
            std::filesystem::path full_path = std::filesystem::path(file_path) / file_name;

            if(!std::filesystem::exists(full_path, ec))
                CreateDefaultConfig(file_path, file_name, default_cfg);
            else
                Log::Write("File %s exists, but cannot be read. Overwrite canceled", file_name);
        }
        catch(const nlohmann::json::exception& e)
        {
            Log::Write("Built-in JSON parse error (%s): %s", file_name, e.what());
            return false;
        }
    }
    return true;
}

bool JsonParser::LoadJsonFromFile(const char* file_path, const char* file_name, nlohmann::json& out_json)
{
    std::filesystem::path full_path = std::filesystem::path(file_path) / file_name;
    std::ifstream file(full_path);

    if(!file.is_open()) 
    {
        Log::Write("Error: configuration file %s not found", file_name);
        return false;
    }

    try { file >> out_json; }
    catch(const nlohmann::json::exception& e) 
    {
        Log::Write("JSON parse error in file %s: %s", file_name, e.what());
        return false;
    }
    return true;
}

bool JsonParser::ParseMainConfig(const nlohmann::json& j)
{
    try 
    {
        //parse uart
        //-------------------------------------------------
        if(!j.contains("rs485") || !j["rs485"].is_object())
        {
            Log::Write("Error: invalid 'rs485' section in configuration file");
            return false;
        }

        const auto& rs485 = j["rs485"];

        if(!rs485.contains("serial_port") || !rs485["serial_port"].is_string() ||
           !rs485.contains("de_pin")      || !rs485["de_pin"].is_number_integer() ||
           !rs485.contains("req_interval")|| !rs485["req_interval"].is_number_unsigned() ||
           !rs485.contains("baudrate")    || !rs485["baudrate"].is_number_unsigned())
        {
            Log::Write("Error: invalid 'rs485' fields in configuration file");
            return false;
        }

        std::string port_str = rs485["serial_port"].get<std::string>();
        std::snprintf(uart_config_.serial_port, sizeof(uart_config_.serial_port), "%s", port_str.c_str());

        uart_config_.de_pin       = rs485["de_pin"].get<int>();
        uart_config_.req_interval = rs485["req_interval"].get<size_t>();
        uart_config_.baudrate     = rs485["baudrate"].get<size_t>();

        //parse server
        //-------------------------------------------------
        if(!j.contains("servers") || !j["servers"].is_array())
        {
            Log::Write("Error: invalid 'servers' section in configuration file");
            return false;
        }

        const auto& servers = j["servers"];
        server_config_.clear();
        server_config_.reserve(servers.size());

        for(const auto& item : servers)
        {
            if(!item.is_object() ||
               !item.contains("name") || !item["name"].is_string() ||
               !item.contains("ip")   || !item["ip"].is_string() ||
               !item.contains("port") || !item["port"].is_number_unsigned())
            {
                Log::Write("Error: invalid fields for one of the servers in configuration file");
                return false;
            }

            ServerConfig srv{};
            std::string name_str = item["name"].get<std::string>();
            std::string ip_str   = item["ip"].get<std::string>();
            std::snprintf(srv.name, sizeof(srv.name), "%s", name_str.c_str());
            std::snprintf(srv.ip,   sizeof(srv.ip),   "%s", ip_str.c_str());
            srv.port = item["port"].get<uint16_t>();
            server_config_.push_back(srv);
        }
    }
    catch(const nlohmann::json::exception& e) 
    {
        Log::Write("Error parsing main_config fields: %s", e.what());
        return false;
    }
    return true;
}

bool JsonParser::ParseDevConfig(const nlohmann::json& j)
{
    if(!j.contains("devices") || !j["devices"].is_array())
    {
        Log::Write("Error: 'devices' array is missing in device config");
        return false;
    }

    g_devices.clear();
    g_devices.reserve(j["devices"].size());

    for(const auto& item : j["devices"])
    {
        if(!item.is_object()) continue;

        DeviceSlot slot;
        std::string name = item.value("name", "unknown");
        slot.name_hash = AutoStruct::HashKey(name);
        slot.addr = item.value("addr", static_cast<uint8_t>(0));

        if(item.contains("fields") && item["fields"].is_array())
        {
            for(const auto& f : item["fields"])
            {
                std::string f_name = f.value("name", "");
                std::string f_type_str = f.value("type", "");

                if(f_name.empty() || f_type_str.empty())
                {
                    Log::Write("Warning: skipped invalid field in device %s", name.c_str());
                    continue;
                }

                AutoStruct::FieldType f_type;
                if(!AutoStruct::ParseType(f_type_str, f_type))
                {
                    Log::Write("Error: unknown field type '%s' in device %s", f_type_str.c_str(), name.c_str());
                    return false;
                }

                slot.auto_struct.AddField(f_name, f_type);
            }
        }

        g_devices.emplace_back(std::move(slot));
    }

    return true;
}

void JsonParser::CreateDefaultConfig(const char* file_path, const char* file_name, std::string_view default_cfg)
{
    std::error_code ec;
    std::filesystem::path dir_path(file_path);

    if(!dir_path.empty() && !std::filesystem::exists(dir_path, ec))
    {
        if(!std::filesystem::create_directories(dir_path, ec))
        {
            Log::Write("Error: failed to create directory %s (%s)", dir_path.string().c_str(), ec.message().c_str());
            return;
        }
    }

    std::filesystem::path full_path = dir_path / file_name;
    std::ofstream out_file(full_path, std::ios::out | std::ios::trunc);

    if(!out_file.is_open())
    {
        Log::Write("Error: failed to create file %s", full_path.string().c_str());
        return;
    }

    out_file << default_cfg;
}