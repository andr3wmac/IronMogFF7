#pragma once

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <filesystem>
namespace fs = std::filesystem;

class Utilities
{
public:
    struct Color
    {
        uint8_t r, g, b;
    };

    // Parses a memory address hex string (optionally prefixed with 0x) into numeric form.
    // Returns false for empty, malformed, or out of range input instead of throwing.
    static bool tryParseAddress(const std::string& addressText, uintptr_t& addressOut)
    {
        std::string str = trim(addressText);

        // Remove "0x" or "0X" prefix if present
        if (str.rfind("0x", 0) == 0 || str.rfind("0X", 0) == 0)
            str = str.substr(2);

        // Up to 16 hex digits, nothing else. strtoull alone would accept signs and trailing junk.
        if (str.empty() || str.size() > 16)
            return false;

        for (unsigned char c : str)
        {
            if (!std::isxdigit(c))
                return false;
        }

        addressOut = static_cast<uintptr_t>(std::strtoull(str.c_str(), nullptr, 16));
        return true;
    }

    static bool isRAMPointer(uint32_t pointer, uint32_t length)
    {
        return pointer >= 0x80100000 && pointer <= 0x80200000 - length;
    }

    // Case insensitive string search
    static inline bool containsIgnoreCase(const std::string& haystack, const std::string& needle)
    {
        auto toLower = [](const std::string& s)
            {
                std::string result = s;
                std::transform(result.begin(), result.end(), result.begin(),
                    [](unsigned char c) { return std::tolower(c); });
                return result;
            };

        std::string haystack_lower = toLower(haystack);
        std::string needle_lower = toLower(needle);

        return haystack_lower.find(needle_lower) != std::string::npos;
    }

    static inline std::string seedToHexString(uint32_t seed) 
    {
        char buffer[9]; // 8 hex digits + null terminator
        snprintf(buffer, sizeof(buffer), "%08X", seed);
        return std::string(buffer);
    }

    static inline uint32_t hexStringToSeed(const std::string& hex)
    {
        uint32_t seed;
        std::istringstream iss(hex);
        iss >> std::hex >> seed;
        return seed;
    }

    template<typename T>
    static void saveArrayToFile(const T* arr, const size_t size, const std::string& filename)
    {
        static_assert(std::is_trivially_copyable<T>::value, "Type must be trivially copyable");

        std::ofstream out(filename, std::ios::binary);
        if (!out) throw std::runtime_error("Failed to open file for writing.");

        out.write(reinterpret_cast<const char*>(&size), sizeof(size));
        out.write(reinterpret_cast<const char*>(arr), size * sizeof(T));
    }

    template<typename T>
    static T* loadArrayFromFile(const std::string& filename)
    {
        static_assert(std::is_trivially_copyable<T>::value, "Type must be trivially copyable");

        std::ifstream in(filename, std::ios::binary);
        if (!in) throw std::runtime_error("Failed to open file for reading.");

        size_t size = 0;
        in.read(reinterpret_cast<char*>(&size), sizeof(size));

        T* arr = new T[size];
        in.read(reinterpret_cast<char*>(arr), size * sizeof(T));

        return arr;
    }

    template<typename T>
    static void saveVectorToFile(const std::vector<T>& vec, const std::string& filename) 
    {
        static_assert(std::is_trivially_copyable<T>::value, "Type must be trivially copyable");

        std::ofstream out(filename, std::ios::binary);
        if (!out) throw std::runtime_error("Failed to open file for writing.");

        size_t size = vec.size();
        out.write(reinterpret_cast<const char*>(&size), sizeof(size));
        out.write(reinterpret_cast<const char*>(vec.data()), size * sizeof(T));
    }

    template<typename T>
    static std::vector<T> loadVectorFromFile(const std::string& filename) 
    {
        static_assert(std::is_trivially_copyable<T>::value, "Type must be trivially copyable");

        std::ifstream in(filename, std::ios::binary);
        if (!in) throw std::runtime_error("Failed to open file for reading.");

        size_t size = 0;
        in.read(reinterpret_cast<char*>(&size), sizeof(size));

        std::vector<T> vec(size);
        in.read(reinterpret_cast<char*>(vec.data()), size * sizeof(T));

        return vec;
    }

    static std::vector<std::string> loadListFromFile(const std::string& filename) 
    {
        std::vector<std::string> lines;

        std::ifstream file(filename);
        if (!file.is_open()) 
        {
            return lines;
        }

        std::string currentLine;
        while (std::getline(file, currentLine)) 
        {
            if (!currentLine.empty()) 
            {
                lines.push_back(currentLine);
            }
        }

        file.close();
        return lines;
    }

    static inline std::string trim(const std::string& str) 
    {
        const char* whitespace = " \t\n\r";
        const auto start = str.find_first_not_of(whitespace);
        if (start == std::string::npos) return "";
        const auto end = str.find_last_not_of(whitespace);
        return str.substr(start, end - start + 1);
    }

    static std::string replaceExtension(const std::string& filename, const std::string& from, const std::string& to)
    {
        std::string result = filename;

        if (result.size() >= from.size() &&
            result.compare(result.size() - from.size(), from.size(), from) == 0) {
            result.replace(result.size() - from.size(), from.size(), to);
        }

        return result;
    }

    static double getTimeMS()
    {
        using namespace std::chrono;
        return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
    }

    static std::string formatTime(uint32_t seconds) 
    {
        uint32_t hours = seconds / 3600;
        uint32_t minutes = (seconds % 3600) / 60;
        uint32_t secs = seconds % 60;

        std::ostringstream oss;
        oss << std::setw(2) << std::setfill('0') << hours << ":"
            << std::setw(2) << std::setfill('0') << minutes << ":"
            << std::setw(2) << std::setfill('0') << secs;
        return oss.str();
    }

    static void splitTime(uint32_t totalSeconds, int& hours, int& minutes, int& seconds)
    {
        hours = totalSeconds / 3600;
        minutes = (totalSeconds % 3600) / 60;
        seconds = totalSeconds % 60;
    }

    static uint32_t toTotalSeconds(int hours, int minutes, int seconds)
    {
        return (hours * 3600) + (minutes * 60) + seconds;
    }

    // Strips extraneous digits from the end to return the most concise number.
    // Example: 3.500001 returns "3.5" and 1.00001 returns "1"
    static std::string formatFloat(float value, int precision = 3) 
    {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(precision) << value;
        std::string s = oss.str();

        auto dot = s.find('.');
        if (dot == std::string::npos) return s;

        s.erase(s.find_last_not_of('0') + 1);
        if (s.back() == '.') s.pop_back();

        return s;
    }

    template<typename T>
    static bool isBitSet(T value, unsigned int bitIndex) 
    {
        static_assert(std::is_integral<T>::value, "isBitSet requires an integral type");

        if (bitIndex >= sizeof(T) * 8) 
        {
            return false;
        }

        return (value & (T(1) << bitIndex)) != 0;
    }

    // A fast non-cryptographic hash function
    static uint32_t fnv1a(const uint8_t* data, uint32_t size)
    {
        uint32_t hash = 2166136261u;
        for (uint32_t i = 0; i < size; ++i)
        {
            hash = (hash ^ data[i]) * 16777619u;
        }
        return hash;
    }

    static uint64_t makeSeed64(uint32_t seed, uint32_t data)
    {
        uint64_t combined = (uint64_t(data) << 32) | seed;

        // MurmurHash3 64-bit mixer
        combined ^= combined >> 33;
        combined *= 0xff51afd7ed558ccd;
        combined ^= combined >> 33;
        combined *= 0xc4ceb9fe1a85ec53;
        combined ^= combined >> 33;

        return combined;
    }

    static uint64_t makeSeed64(uint32_t seed, uint16_t data16, uint8_t data8)
    {
        // Pack: [16-bit data16 | 8-bit data8 | 8-bit padding/zero]
        uint32_t packedData = (uint32_t(data16) << 16) | data8;
        return makeSeed64(seed, packedData);
    }

    static float getDistance(int x1, int y1, int x2, int y2)
    {
        int64_t dx = static_cast<int64_t>(x2) - x1;
        int64_t dy = static_cast<int64_t>(y2) - y1;
        return std::sqrt(static_cast<float>(dx * dx + dy * dy));
    }

    static std::string sanitizeName(const std::string& name) 
    {
        std::string result;
        result.reserve(name.size());

        for (unsigned char c : name) 
        {
            if (std::isalnum(c))
            {
                result += c;
            }
        }

        return result;
    }

    static Color HSVtoRGB(float h, float s, float v) 
    {
        float f = h / 60.0f;
        int hi = static_cast<int>(std::floor(f)) % 6;
        f = f - std::floor(f);

        float p = v * (1.0f - s);
        float q = v * (1.0f - (f * s));
        float t = v * (1.0f - ((1.0f - f) * s));

        float r, g, b;
        switch (hi) 
        {
            case 0: r = v; g = t; b = p; break;
            case 1: r = q; g = v; b = p; break;
            case 2: r = p; g = v; b = t; break;
            case 3: r = p; g = q; b = v; break;
            case 4: r = t; g = p; b = v; break;
            case 5: r = v; g = p; b = q; break;
        }

        return Color
        {
            static_cast<uint8_t>(r * 255),
            static_cast<uint8_t>(g * 255),
            static_cast<uint8_t>(b * 255)
        };
    }

    template<class T>
    static constexpr const T& clamp(const T& v, const T& lo, const T& hi) 
    {
        return (v < lo) ? lo : (hi < v) ? hi : v;
    }

    template<class T, class U>
    static constexpr T lerp(const T& a, const T& b, const U& t)
    {
        return a + t * (b - a);
    }

    // Ensures min and max are in the correct order. 
    // Prevents undefined behaviour in things like uniform_real_distribution.
    template<class T>
    static constexpr std::pair<T, T> orderedRange(const T& minValue, const T& maxValue)
    {
        return (maxValue < minValue) ? std::pair<T, T>{ maxValue, minValue }
                                     : std::pair<T, T>{ minValue, maxValue };
    }

    template <typename Target, typename Source>
    static Target clampTo(Source value) 
    {
        double dValue = static_cast<double>(value);
        double minB = static_cast<double>(std::numeric_limits<Target>::min());
        double maxB = static_cast<double>(std::numeric_limits<Target>::max());

        return static_cast<Target>(std::clamp(dValue, minB, maxB));
    }

    static bool isFileInFolder(const fs::path& folderPath, const fs::path& targetPath) 
    {
        // Resolve both to absolute, simplified paths
        fs::path canonicalFolder = fs::weakly_canonical(folderPath);
        fs::path canonicalTarget = fs::weakly_canonical(targetPath);

        // Compare the path components
        auto [folderEnd, targetEnd] = std::mismatch(
            canonicalFolder.begin(), canonicalFolder.end(),
            canonicalTarget.begin(), canonicalTarget.end()
        );

        return folderEnd == canonicalFolder.end();
    }

    // Strips white space and other symbols to produce an Ini friendly key
    static std::string toIniKey(const std::string& name)
    {
        std::string result;
        bool capitalizeNext = true;

        for (unsigned char c : name)
        {
            if (std::isalpha(c))
            {
                result += capitalizeNext ? std::toupper(c) : std::tolower(c);
                capitalizeNext = false;
            }
            else if (std::isdigit(c))
            {
                result += c;
                capitalizeNext = true; // .title() capitalizes after digits
            }
            else if (c == ' ')
            {
                capitalizeNext = true;
            }
            // other characters: skip without changing capitalizeNext
        }

        return result;
    }
};
