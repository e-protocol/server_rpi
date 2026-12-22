#ifndef AUTO_STRUCT_HPP
#define AUTO_STRUCT_HPP

#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

/**
 * Description: Runtime struct to build from JSON fields
 * Version:     1.0
 * Author:      E-protocol
 */

/**
 * @brief Runtime struct from JSON
 */
class AutoStruct
{
public:
    enum class FieldType : uint8_t
    {
        U8, I8,
        U16, I16,
        U32, I32,
        F32, F64
    };

    static constexpr uint32_t HashKey(std::string_view str) noexcept
    {
        uint32_t hash = 2166136261u;
        for(char c : str)
        {
            hash ^= static_cast<uint8_t>(c);
            hash *= 16777619u;
        }
        return hash;
    }

    struct HashedKey
    {
        uint32_t hash;

        constexpr HashedKey(const char* str) noexcept : hash(HashKey(str)) {}
        constexpr HashedKey(std::string_view str) noexcept : hash(HashKey(str)) {}
        constexpr HashedKey(uint32_t h) noexcept : hash(h) {}
    };

    /**
     * @brief Convert JSON field to internal types
     */
    static bool ParseType(std::string_view type_str, FieldType& out_type) noexcept
    {
        if(type_str == "uint8")  { out_type = FieldType::U8;  return true; }
        if(type_str == "int8" || type_str == "char") { out_type = FieldType::I8; return true; }
        if(type_str == "uint16") { out_type = FieldType::U16; return true; }
        if(type_str == "int16")  { out_type = FieldType::I16; return true; }
        if(type_str == "uint32") { out_type = FieldType::U32; return true; }
        if(type_str == "int32")  { out_type = FieldType::I32; return true; }
        if(type_str == "float")  { out_type = FieldType::F32; return true; }
        if(type_str == "double") { out_type = FieldType::F64; return true; }
        return false;
    }

    /**
     * @brief call on JSON parsing
     */
    void AddField(std::string_view name, FieldType type)
    {
        uint8_t sz = GetTypeSize(type);
        fields_.push_back({HashKey(name), static_cast<uint16_t>(buffer_.size()), sz, type});
        buffer_.resize(buffer_.size() + sz, 0);
    }

    /**
     * @brief Put raw bytes into AutoStruct, len must be same as AutoStruct raw data size
     */
    bool WriteRaw(const void* src, size_t len) noexcept
    {
        if(!src || len != buffer_.size() || buffer_.empty()) return false;
        std::memcpy(buffer_.data(), src, buffer_.size());
        return true;
    }

    uint8_t* Data() noexcept { return buffer_.data(); }                 ///< Direct access to raw bytes
    const uint8_t* Data() const noexcept { return buffer_.data(); }     ///< Direct access to raw bytes
    size_t Size() const noexcept { return buffer_.size(); }             ///< Raw bytes size

    /**
     * @brief fast read data field (hash is calculated at compile time)
     */
    template<typename T>
    bool Get(HashedKey key, T& out_val) const noexcept
    {
        for(const auto& f : fields_)
        {
            if(f.key_hash == key.hash)
            {
                if(sizeof(T) != f.size) return false;
                std::memcpy(&out_val, buffer_.data() + f.offset, sizeof(T));
                return true;
            }
        }
        return false;
    }

    /**
     * @brief fast write value to field
     */
    template<typename T>
    bool Set(HashedKey key, T val) noexcept
    {
        for(const auto& f : fields_)
        {
            if(f.key_hash == key.hash)
            {
                if(sizeof(T) != f.size) return false;
                std::memcpy(buffer_.data() + f.offset, &val, sizeof(T));
                return true;
            }
        }
        return false;
    }

private:
    struct FieldDesc
    {
        uint32_t key_hash;
        uint16_t offset;
        uint8_t size;
        FieldType type;
    };

    static constexpr uint8_t GetTypeSize(FieldType type) noexcept
    {
        switch(type)
        {
            case FieldType::U8:  case FieldType::I8:  return 1;
            case FieldType::U16: case FieldType::I16: return 2;
            case FieldType::U32: case FieldType::I32: case FieldType::F32: return 4;
            case FieldType::F64: return 8;
        }
        return 0;
    }

    std::vector<FieldDesc> fields_;
    std::vector<uint8_t> buffer_;
};

#endif /*AUTO_STRUCT_HPP*/

//Example
//------------------------------------------------------------------
// #include <iostream>
// #include <nlohmann/json.hpp>
// #include "auto_struct.hpp"

// using json = nlohmann::json;

// int main() {
//     // 1. Struct schema definition in JSON (e.g., telemetry packet)
//     std::string schema_str = R"([
//         {"name": "id",   "type": "uint8"},
//         {"name": "temp", "type": "float"},
//         {"name": "time", "type": "uint32"}
//     ])";

//     AutoStruct packet;

//     // 2. Parse JSON schema and build fields
//     for (const auto& item : json::parse(schema_str)) {
//         AutoStruct::FieldType type;
//         if (AutoStruct::ParseType(item["type"].get<std::string>(), type)) {
//             packet.AddField(item["name"].get<std::string>(), type);
//         }
//     }

//     // 3. Write raw bytes (e.g., received from UART / socket: 1 + 4 + 4 = 9 bytes)
//     // id = 42 (0x2A), temp = 25.5f (0x41CC0000), time = 1000 (0x000003E8) in Little-Endian
//     const uint8_t rx_bytes[] = { 0x2A, 0x00, 0x00, 0xCC, 0x41, 0xE8, 0x03, 0x00, 0x00 };
//     packet.WriteRaw(rx_bytes, sizeof(rx_bytes));

//     // 4. Read field values by name (hash is computed at compile time)
//     uint8_t id = 0;
//     float temp = 0.0f;
//     uint32_t time = 0;

//     packet.Get("id", id);
//     packet.Get("temp", temp);
//     packet.Get("time", time);

//     std::cout << "ID: " << +id << ", Temp: " << temp << ", Time: " << time << "\n";

//     // 5. Modify a field and get the raw byte buffer to send back
//     packet.Set("temp", 36.6f);
//     const uint8_t* tx_bytes = packet.Data(); // pointer to buffer of size packet.Size()
// }