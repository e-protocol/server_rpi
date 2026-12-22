#ifndef JSON_PARSER
#define JSON_PARSER

#include "../inc/defines.h"
#include <vector>

/**
 * @brief Singleton
 */
class JsonParser
{
    std::vector<ServerConfig> server_config_;
    UartConfig uart_config_;

public:
    bool Init();
    static JsonParser& Get()
    {
        static JsonParser instance;
        return instance;
    }

    const UartConfig& GetUartConfig() const { return uart_config_; }
    const std::vector<ServerConfig>& GetServerConfig() const { return server_config_; }

private:
    JsonParser() = default;
    ~JsonParser() = default;

    JsonParser(const JsonParser&) = delete;
    JsonParser& operator=(const JsonParser&) = delete;
    JsonParser(JsonParser&&) = delete;
    JsonParser& operator=(JsonParser&&) = delete;

    bool LoadOrDefault(const char* file_path, const char* file_name, std::string_view default_cfg, nlohmann::json& out_json);
    bool LoadJsonFromFile(const char* file_path, const char* file_name, nlohmann::json& out_json);
    bool ParseMainConfig(const nlohmann::json& j);
    bool ParseDevConfig(const nlohmann::json& j);
    void CreateDefaultConfig(const char* file_path, const char* file_name, std::string_view default_cfg);
};

#endif /*JSON_PARSER*/